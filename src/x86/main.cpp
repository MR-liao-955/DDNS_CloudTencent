#include <iostream>
#include <string.h>
#include <stdio.h>
#include <iostream>
#include <fstream>
#include <sstream>

#include "custom_cloudTencent.hpp"
#include "check_ip_wan.hpp"

// 用于 json 解析库使用。
extern void *ddns_mem_alloc(int size);
extern void ddns_mem_free(void **ptr);

config_t g_file_config;

void *ddns_mem_alloc(int size) {
    void *p=NULL;
    if(size){
        p = (void*)malloc(size);
    }
    if(p != NULL){
        memset(p, 0, size);
    }
    return p;
}

void ddns_mem_free(void **ptr){
    if(ptr != NULL && *ptr != NULL){
        free(*ptr);
        *ptr = NULL;
    }
}


static void file_config_read(void){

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

        // sub
        if (line.compare(0, 12, "domain_name=") == 0) {
            g_file_config.domain_name = line.substr(12);
        }
        else if (line.compare(0, 15, "domain_subname=") == 0) {
            g_file_config.domain_subname = line.substr(15);
        }
        else if (line.compare(0, 18, "check_ip_url_ipv4=") == 0) {       // 监测当前 IP 是否是公网IP的网址
            g_file_config.check_ip_url_ipv4 = line.substr(18);
        }
        else if (line.compare(0, 18, "check_ip_url_ipv6=") == 0) {       // 监测当前 IP 是否是公网IP的网址
            g_file_config.check_ip_url_ipv6 = line.substr(18);
        }
        else if (line.compare(0, 17, "certbot_txt_acme=") == 0) {        // 证书主域名的主机名部分
            g_file_config.certbot_txt_acme = line.substr(17);
        }
        else if (line.compare(0, 19, "certbot_txt_record=") == 0) {      // certbot 验证值
            g_file_config.certbot_txt_record = line.substr(19);
        }

    }

    if(!g_file_config.domain_subname.empty())
        g_file_config.domain_full = g_file_config.domain_subname + "." + g_file_config.domain_name;
    else
        g_file_config.domain_full = g_file_config.domain_name;

    printf("[%s] domain_name = %s\n", __func__, g_file_config.domain_name.c_str());
    printf("[%s] domain_subname = %s\n", __func__, g_file_config.domain_subname.c_str());
    printf("[%s] domain_full = %s\n", __func__, g_file_config.domain_full.c_str());
    printf("[%s] check_ip_url_ipv4 = %s\n", __func__, g_file_config.check_ip_url_ipv4.c_str());
    printf("[%s] check_ip_url_ipv6 = %s\n", __func__, g_file_config.check_ip_url_ipv6.c_str());
    printf("[%s] certbot_txt_acme   = [%s]\n", __func__, g_file_config.certbot_txt_acme.c_str());
    printf("[%s] certbot_txt_record = [%s]\n", __func__, g_file_config.certbot_txt_record.c_str());

}

int main() {

    std::cout << "============= ddns tool [version:"<< VERSION <<"] ===========" << std::endl;

    file_config_read();

    _IPv4 &ip_v4 = _IPv4::getInstance(g_file_config.domain_full);
    _IPv6 &ip_v6 = _IPv6::getInstance(g_file_config.domain_full);

    // 本地 IP 检查
    check_demo_http_check();

    // 腾讯云接口
    cloudTencent_dnspod &dnspod = cloudTencent_dnspod::getInstance();

    dnspod.dnspod_domain_list();

    // certbot TXT 更新 (可选): 仅在 ddns_config.txt 配置了 certbot_txt_record 时触发。
    // certbot_txt_acme 决定 _acme-challenge 记录的子域名:
    //   video.dearl.top 证书      -> certbot_txt_acme=video   -> _acme-challenge.video
    //   *.dearl.top / dearl.top   -> certbot_txt_acme 留空    -> _acme-challenge
    if(!g_file_config.certbot_txt_record.empty()){
        std::string acme_sub = g_file_config.certbot_txt_acme.empty()
        ? "_acme-challenge"
        : "_acme-challenge." + g_file_config.certbot_txt_acme;
        dnspod.acme_name = acme_sub;
        dnspod.dnspod_record_list_with_Keyword("TXT", acme_sub);         // 获取 TXT 记录列表, 用于 ACME 验证

        DEBUG_PRINT(" dnspod.acme_name = %s !\n", dnspod.acme_name.c_str());
        DEBUG_PRINT(" judge txt record need modify !\n");
        if(g_file_config.certbot_txt_record != dnspod.record_TXT.value){
            // 目标值不存在(或已有记录值不同)时新建, 绝不覆盖已有记录——
            // dearl.top 与 *.dearl.top 共用同一个 _acme-challenge 记录名但验证值不同,
            // 多个值必须同时保留, LE 才会全部通过; 覆盖会毁掉前一个标识要用的值。
            dnspod.dnspod_record_TXT_create(dnspod.acme_name, g_file_config.certbot_txt_record);
        };
    }

    // 获取解析记录，并删掉其他只保留一个。
    dnspod.dnspod_record_list_filter();

    dnspod.record_delete_remain_one();

    // 记录 dnspod 的 ip 到 Ipaddress 类
    ip_v4.ip_domain = dnspod.record_ipv4.empty() ? "" : dnspod.record_ipv4[0].value;

    ip_v6.ip_domain = dnspod.record_ipv6.empty() ? "" : dnspod.record_ipv6[0].value;

    // 如果是 本地IP 是公网 IP
    if(_RETURN_SUCC == ip_v4.match_wanip_need_modify()){
        dnspod.dnspod_record_modify(cloudTencent_dnspod::CLASS_IPV4, ip_v4.ip_ddns_modify);
    }

    if(_RETURN_SUCC == ip_v6.match_wanip_need_modify()){
        dnspod.dnspod_record_modify(cloudTencent_dnspod::CLASS_IPV6, ip_v6.ip_ddns_modify);
    }

}
