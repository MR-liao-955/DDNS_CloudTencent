#include "custom_cloudTencent.hpp"
#include "custom_cloudTencent_response_decode.hpp"

#include <ctime>
#include <random>
#include <iostream>
#include <fstream>
#include <sstream>
#include <stdio.h>
#include <iomanip>
#include <openssl/hmac.h>
#include <openssl/evp.h>
#include <openssl/sha.h>

#include "config.h"
#include "tretap_cJSON.h"

#include "curl_request_api.hpp"

using namespace std;

extern int tretap_base64_encode( unsigned char *dst, unsigned int *dlen, const unsigned char *src, unsigned int slen );

string HexEncode(const string &input) {
    static const char *const lut = "0123456789abcdef";
    size_t len = input.length();

    string output;
    output.reserve(2 * len);
    for (size_t i = 0; i < len; ++i) {
        const unsigned char c = input[i];
        output.push_back(lut[c >> 4]);
        output.push_back(lut[c & 15]);
    }
    return output;
}

string HmacSha256(const string &key, const string &input) {
    unsigned char hash[32];

    HMAC_CTX *h;
#if OPENSSL_VERSION_NUMBER < 0x10100000L
    HMAC_CTX hmac;
    HMAC_CTX_init(&hmac);
    h = &hmac;
#else
    h = HMAC_CTX_new();
#endif

    HMAC_Init_ex(h, &key[0], key.length(), EVP_sha256(), NULL);
    HMAC_Update(h, (unsigned char *)&input[0], input.length());
    unsigned int len = 32;
    HMAC_Final(h, hash, &len);

#if OPENSSL_VERSION_NUMBER < 0x10100000L
    HMAC_CTX_cleanup(h);
#else
    HMAC_CTX_free(h);
#endif

    std::stringstream ss;
    ss << std::setfill('0');
    for (int i = 0; i < len; i++) {
        ss << hash[i];
    }

    return (ss.str());
}

string sha256Hex(const string &str) {
    char buf[3];
    unsigned char hash[SHA256_DIGEST_LENGTH];
    SHA256_CTX sha256;
    SHA256_Init(&sha256);
    SHA256_Update(&sha256, str.c_str(), str.size());
    SHA256_Final(hash, &sha256);
    std::string NewString = "";
    for (int i = 0; i < SHA256_DIGEST_LENGTH; i++) {
        snprintf(buf, sizeof(buf), "%02x", hash[i]);
        NewString = NewString + buf;
    }
    return NewString;
}

void cloudTencent_dnspod::file_security_config_read(void){

    /* 读取文件中的 keyid 和 key */
    std::stringstream file_read;
    std::ifstream file(CONFIG_PATH);
    file_read << file.rdbuf();
    std::string config = file_read.str();
    std::stringstream ss(config);
    std::string line;
    while (std::getline(ss, line)) {
        // Windows 文本文件可能存在 \r
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        // ';' 是配置项结束符
        size_t pos = line.find(';');
        if (pos != std::string::npos) {
            line = line.substr(0, pos);
        }

        if (line.compare(0, 4, "key=") == 0) {
            security_key = line.substr(4);
        }
        else if (line.compare(0, 6, "keyid=") == 0) {
            security_id = line.substr(6);
        }
    }

    DEBUG_PRINT("secret_key: %s\n", security_key.c_str());
    DEBUG_PRINT("secret_id : %s\n", security_id.c_str());
}

// curl 写回调，用于接收服务器返回的数据
static size_t record_info_write_cb(void *contents, size_t size, size_t nmemb, void *userp)
{
    size_t totalSize = size * nmemb;
    string *output = static_cast<string *>(userp);
    output->append(static_cast<char *>(contents), totalSize);
    return totalSize;
}

void cloudTencent_dnspod::generate_http_header(curl_slist **headers, string action)
{
    string temp;
    temp = "Authorization: " + request_authorization;
    *headers = curl_slist_append(*headers, temp.data());

    temp = "Content-Type: " + request_content_type;     //content-type:application/json; charset=utf-8\nhost:"TENCENT_REQUEST_URL"\n";
    *headers = curl_slist_append( *headers, temp.data());

    *headers = curl_slist_append(*headers, "Host: " TENCENT_REQUEST_URL);

    temp ="X-TC-Action: " + action;
    *headers = curl_slist_append( *headers, temp.data());

    temp = "X-TC-Timestamp: " +std::to_string(request_timestamp);
    *headers = curl_slist_append( *headers, temp.data());

    temp = "X-TC-Version: "+ request_version;
    *headers = curl_slist_append( *headers, temp.data());
    *headers = curl_slist_append( *headers, "X-TC-Language: zh-CN");

    *headers = curl_slist_append( *headers, "X-TC-Token: ");    //string tokenHeader = "X-TC-Token: " + TOKEN;
}

/***
 * @brief: 生成 signature 用于鉴权
 * @param: input: 请求方法 + 请求主机 +请求路径 + ? + 请求字符串。
 *          input_len: strlen(input);
 * @doc: https://cloud.tencent.com/document/api/1427/56190
 * @status: 还未验证
 */
void cloudTencent_dnspod::generate_http_authorization(string method, string payload)
{
    time_t t = time(nullptr);
    char timestamp_str[32];
    struct tm utc_time;
    // timestamp 初始化
    gmtime_r(&t, &utc_time);
    strftime(timestamp_str,sizeof(timestamp_str),"%Y-%m-%d",&utc_time);
    request_timestamp= t;
    request_time_utc = timestamp_str;

    // ************* 步骤 1：拼接规范请求串 *************
    string httpRequestMethod = method;
    string canonicalUri = "/";
    string canonicalQueryString = "";
    string canonicalHeaders = "content-type:application/json\nhost:"TENCENT_REQUEST_URL"\n";
    string signedHeaders = "content-type;host";
    string hashedRequestPayload = sha256Hex(payload);
    string canonicalRequest = httpRequestMethod + "\n" + canonicalUri + "\n" + canonicalQueryString + "\n"
                              + canonicalHeaders + "\n" + signedHeaders + "\n" + hashedRequestPayload;

    // ************* 步骤 2：拼接待签名字符串 *************
    string algorithm = "TC3-HMAC-SHA256";
    string RequestTimestamp = to_string(request_timestamp);
    string credentialScope = request_time_utc + "/" + "dnspod" + "/" + "tc3_request";
    string hashedCanonicalRequest = sha256Hex(canonicalRequest);
    string stringToSign = "TC3-HMAC-SHA256";
    stringToSign.append("\n")
                .append(RequestTimestamp)
                .append("\n")
                .append(credentialScope)
                .append("\n")
                .append(hashedCanonicalRequest);

    // ************* 步骤 3：计算签名 *************
    string kKey = "TC3" + security_key;
    string kDate = HmacSha256(kKey, request_time_utc.data());
    string kService = HmacSha256(kDate, "dnspod");
    string kSigning = HmacSha256(kService, "tc3_request");
    string signature = HexEncode(HmacSha256(kSigning, stringToSign));
    // ************* 步骤 4：拼接 Authorization *************
    request_authorization = algorithm + " " + "Credential=" + security_id + "/" + credentialScope + ", "
                        + "SignedHeaders=" + signedHeaders + ", " + "Signature=" + signature;

#if 0
    DEBUG_PRINT("\n========== TC3 DEBUG ==========\n");
    DEBUG_PRINT("httpRequestMethod = [%s]\n", httpRequestMethod.c_str());
    DEBUG_PRINT("canonicalUri      = [%s]\n", canonicalUri.c_str());
    DEBUG_PRINT("canonicalQuery    = [%s]\n", canonicalQueryString.c_str());
    DEBUG_PRINT("canonicalHeaders  = [%s]\n", canonicalHeaders.c_str());
    DEBUG_PRINT("signedHeaders     = [%s]\n", signedHeaders.c_str());
    DEBUG_PRINT("payload           = [%s]\n", payload.c_str());
    DEBUG_PRINT("hashedPayload     = [%s]\n", hashedRequestPayload.c_str());

    DEBUG_PRINT("\n----- canonicalRequest -----\n");
    DEBUG_PRINT("%s", canonicalRequest.c_str());
    DEBUG_PRINT("\n----- canonicalRequest END -----\n");

    DEBUG_PRINT("request_timestamp = [%ld]\n", request_timestamp);
    DEBUG_PRINT("request_time_utc  = [%s]\n", request_time_utc.c_str());
    DEBUG_PRINT("credentialScope   = [%s]\n", credentialScope.c_str());

    DEBUG_PRINT("hashedCanonicalRequest = [%s]\n",
        hashedCanonicalRequest.c_str());

    DEBUG_PRINT("\n----- stringToSign -----\n");
    DEBUG_PRINT("%s", stringToSign.c_str());
    DEBUG_PRINT("\n----- stringToSign END -----\n");

    DEBUG_PRINT("========== TC3 DEBUG END ==========\n\n");
#endif
}

void cloudTencent_dnspod::record_delete_remain_one()
{

    // 跳过第一个元素。
    if(record_ipv4.size() > 1){
        for(auto it = record_ipv4.begin() + 1; it != record_ipv4.end() ; ++it){
            dnspod_record_delete(g_file_config.domain_name, it->id);
        }
    }

    if(record_ipv6.size() > 1){
        for(auto it = record_ipv6.begin() + 1; it != record_ipv6.end() ; ++it){
            dnspod_record_delete(g_file_config.domain_name, it->id);
        }
    }
    DEBUG_PRINT("[done]\n");
}


/**
 * @brief: 获取域名列表
 * @哈基mi
 * @doc: https://cloud.tencent.com/document/product/1427/56172
 * @data: 2026/10/2
 * @author: DearL- Arthur
 */
bool cloudTencent_dnspod::dnspod_domain_list()
{
    struct curl_slist *headers = NULL;

    string url = "https://" TENCENT_REQUEST_URL;

    string request_action = "DescribeDomainList";

    // 生成 authorization 用于请求头
    generate_http_authorization("POST","{}");

    generate_http_header(&headers, request_action);

    string response = curl_request(url.data(), "POST", "{}", 2, headers, (curl_cb )record_info_write_cb);

    DEBUG_PRINT("done !\n");

    return tencentcloud_decode_domain_list(response, this);
}

//DescribeRecordList
/**
 * @brief: 获取解析记录列表
 * @doc: https://cloud.tencent.com/document/product/1427/56166
 * @data: 2026/10/3
 * @author: DearL - Arthur
 * @used: 获取 TXT 解析记录,用于 ACME 验证, 通过 certbot 申请 let's encrypt 证书使用。
*/
bool cloudTencent_dnspod::dnspod_record_list_with_Keyword(string record_type, string keyword)
{
    string payload;
    struct curl_slist *headers = NULL;

    string request_action = "DescribeRecordList";

    string url = "https://" TENCENT_REQUEST_URL;

    payload = "{\"Domain\": \"" + g_file_config.domain_name + "\", \"RecordType\": \"" + record_type + "\", \"Keyword\": \"" + keyword + "\"}";

    DEBUG_PRINT("payload:[%s]\n", payload.data());
    // 生成 authorization 用于请求头
    generate_http_authorization("POST",payload);

    generate_http_header(&headers, request_action);

    string response = curl_request(url.data(), "POST", payload.data(), 2, headers, (curl_cb )record_info_write_cb);

    DEBUG_PRINT("done !\n");

    return tencentcloud_decode_record_list_filter(response, this);
}



// DescribeRecordLineList
/**
 * @brief: 获取解析记录列表, 主要为了获取 LineList, 当然，当前不需要。使用默认即可。
 * @doc: https://cloud.tencent.com/document/api/1427/56167
 * @data: 2026/10/5
 * @author: DearL - Arthur
 * @TODO: 解析函数实现。
 *
*/
bool cloudTencent_dnspod::dnspod_record_line_list()
{
    string payload;
    struct curl_slist *headers = NULL;

    string request_action = "DescribeRecordLineList";

    // 需要参数： Domain + DomainGrade
    string url = "https://" TENCENT_REQUEST_URL;
    if  (g_file_config.domain_subname.empty()){

        payload = "{\"Domain\": \"" + g_file_config.domain_name + "\"}";
    }else{

        payload = "{\"Domain\": \"" + g_file_config.domain_name + "\", \"DomainGrade\": \"" + domain_grade + "\"}";
    }

    // 生成 authorization 用于请求头
    generate_http_authorization("POST",payload);

    generate_http_header(&headers, request_action);

    string response = curl_request(url.data(), "POST", payload.data(), 2, headers, (curl_cb )record_info_write_cb);

    DEBUG_PRINT("done !\n");

    return true;
}




/**
 * doc: https://cloud.tencent.com/document/product/1427/95521
 */
bool cloudTencent_dnspod::dnspod_record_list_filter()
{
    string payload;
    struct curl_slist *headers = NULL;

    string request_action = "DescribeRecordFilterList";

    string url = "https://" TENCENT_REQUEST_URL;
    if  (g_file_config.domain_subname.empty())
        payload = "{\"Domain\": \"" + g_file_config.domain_name + "\"}";
    else
        payload = "{\"Domain\": \"" + g_file_config.domain_name + "\", \"SubDomain\": \"" + g_file_config.domain_subname + "\", \"IsExactSubDomain\": true}";

    DEBUG_PRINT("payload:[%s]\n", payload.data());

    generate_http_authorization("POST",payload);

    generate_http_header(&headers, request_action);

    string response = curl_request(url.data(), "POST", payload.data(), 2, headers, (curl_cb )record_info_write_cb);

    DEBUG_PRINT("done !\n");

    return tencentcloud_decode_record_list_filter(response, this);
}



/**
 * @brief: 根据record id 清理其它 A和 AAAA 记录的 record，只保留一个
 *          先执行 dnspod_record_list_filter 记录所有对应 A 和 AAA 记录的 ID
 * @param ip_type: IP 类型
 * @doc: https://cloud.tencent.com/document/product/1427/56176
 * @return: 0 表示成功，非 0 表示失败
 * @status: TODO::未完成！！！ 此接口暂时不启用。
 */
bool cloudTencent_dnspod::dnspod_record_delete(string domain, uint32_t record_id)
{
    string payload;
    struct curl_slist *headers = NULL;

    string request_action = "DeleteRecord";

    /*
        payload 所需参数
        Domain	是	String	域名   示例值：dnspod.cn
        RecordId	是	Integer	记录 ID 。可以通过接口DescribeRecordList查到所有的解析记录列表以及对应的RecordId
    */
    string url = "https://" TENCENT_REQUEST_URL;

    payload = "{\"Domain\": \"" + domain
                + "\", \"RecordId\": " +  to_string(record_id)
                + "}";

    DEBUG_PRINT("payload:[%s]\n", payload.data());
    generate_http_authorization("POST",payload);

    generate_http_header(&headers, request_action);

    string response = curl_request(url.data(), "POST", payload.data(), 2, headers, (curl_cb )record_info_write_cb);

    DEBUG_PRINT("done !\n");

    return true;
}



/**
 * @doc: https://cloud.tencent.com/document/product/1427/56157
 * @brief: 修改解析记录 ModifyRecord
 * */
int cloudTencent_dnspod::dnspod_record_modify(ip_type_t ip_type, string ip_addr)
{
    string payload;
    struct curl_slist *headers = NULL;
    DEBUG_PRINT("entry ip:[%s]\n", ip_addr.data());
    string request_action = "ModifyRecord";

    /*
        payload 所需参数
        -------------------------------
        Domain -- String
        RecordType  -- String  比如 "A"    "AAAA" "CNAME" "TXT"
        RecordLine  -- String  比如 "默认"
        Value       -- String
        RecordId    -- Integer
        SubDomain   -- String
    */
   std::vector<record_list_t>&  record = (ip_type == CLASS_IPV6) ? record_ipv6 : record_ipv4;
   if(record.empty()){
       DEBUG_PRINT("record is empty, record id not found ~~\n");
       return _RETURN_FAIL;
    }

    string url = "https://" TENCENT_REQUEST_URL;
    payload = "{\"Domain\": \"" + g_file_config.domain_name
            + "\", \"RecordType\": \"" + record[0].type
            + "\", \"RecordLine\": \"默认"
            + "\", \"Value\": \"" +  ip_addr
            + "\", \"RecordId\": " +  to_string(record[0].id);

    if  (g_file_config.domain_subname.empty())
        payload += "}";
    else{
        payload = payload  + ", \"SubDomain\": \"" +  g_file_config.domain_subname
            + "\"}";
    }

    DEBUG_PRINT("payload:[%s]\n", payload.data());
    generate_http_authorization("POST",payload);

    generate_http_header(&headers, request_action);

    string response = curl_request(url.data(), "POST", payload.data(), 2, headers, (curl_cb )record_info_write_cb);

    DEBUG_PRINT("done !\n");

    return _RETURN_SUCC;

}


/**
 * @brief: 修改解析记录 ModifyTXTRecord
 * @param ip_type: IP 类型
 * @return: 0 表示成功，非 0 表示失败
 * @status: TODO::未完成！！！ 此接口暂时不启用。
 * @doc: https://cloud.tencent.com/document/product/1427/112177
 */
int cloudTencent_dnspod::dnspod_record_TXT_modify(uint64_t record_id, string record_name, string txt_val)
{
    string payload;
    struct curl_slist *headers = NULL;

    string request_action = "ModifyTXTRecord";

    /*
    参考
    _acme-challenge.server
    TXT
    默认
    MbSqsemRHGAL6N03662rTFddAmp8J6iJTiiMQWD7GVQ
    */

    /*
        payload 所需参数
        1. Domain -- String
        2. Value -- String
        3. RecordLine -- String
        4. RecordId -- Integer
        SubDomain -- String
    */
    string url = "https://" TENCENT_REQUEST_URL;

    payload = "{\"Domain\": \"" + g_file_config.domain_name
                + "\", \"SubDomain\": \"" + record_name
                + "\", \"Value\": \"" +  txt_val
                + "\", \"RecordLine\": \"默认"
                + "\", \"RecordId\": " +  to_string(record_id)
                + "}";

    DEBUG_PRINT("payload:[%s]\n", payload.data());
    generate_http_authorization("POST",payload);

    generate_http_header(&headers, request_action);

    string response = curl_request(url.data(), "POST", payload.data(), 2, headers, (curl_cb )record_info_write_cb);

    DEBUG_PRINT("done !\n");

    return _RETURN_SUCC;
}


/**
 * @brief: 添加 TXT 记录 CreateTXTRecord
 * @param record_name: 记录子域名, 如 _acme-challenge.video
 * @param txt_val: TXT 记录值
 * @return: 0 表示成功, 非 0 表示失败
 * @doc: DNSPod 文档中心 -> 记录相关接口 -> 添加TXT记录 (CreateTXTRecord)
 */
int cloudTencent_dnspod::dnspod_record_TXT_create(string record_name, string txt_val)
{
    string payload;
    struct curl_slist *headers = NULL;

    string request_action = "CreateTXTRecord";

    /*
        payload 所需参数
        1. Domain -- String
        2. SubDomain -- String
        3. Value -- String
        4. RecordLine -- String
    */
    string url = "https://" TENCENT_REQUEST_URL;

    payload = "{\"Domain\": \"" + g_file_config.domain_name
                + "\", \"SubDomain\": \"" + record_name
                + "\", \"Value\": \"" +  txt_val
                + "\", \"RecordLine\": \"默认"
                + "\"}";

    DEBUG_PRINT("payload:[%s]\n", payload.data());
    generate_http_authorization("POST",payload);

    generate_http_header(&headers, request_action);

    string response = curl_request(url.data(), "POST", payload.data(), 2, headers, (curl_cb )record_info_write_cb);

    DEBUG_PRINT("done !\n");

    return _RETURN_SUCC;
}

