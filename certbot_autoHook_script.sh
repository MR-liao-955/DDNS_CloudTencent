#!/bin/bash
# =============================================================
# certbot auth hook 脚本 — 更新腾讯云 DNSPod 的 _acme-challenge TXT 记录
#
# 用途: 配合 `certbot --manual-auth-hook` 使用, 完成 DNS-01 (TXT) 验证。
#   certbot 在为域名签发/续期证书时, 会设置以下环境变量并调用本脚本:
#     CERTBOT_DOMAIN      需要验证的域名, 如 dearl.top / video.dearl.top
#                         泛域名 *.dearl.top 时, certbot 传入的是根域名 dearl.top
#     CERTBOT_VALIDATION  需要写入 TXT 记录的验证值
#
# 流程:
#   1. 从 CERTBOT_DOMAIN 推导 _acme-challenge 记录子域名
#        video.dearl.top  -> _acme-challenge.video
#        dearl.top        -> _acme-challenge          (泛域名/根级)
#   2. 把子域名和验证值写入 ddns_config.txt 的
#      certbot_txt_acme / certbot_txt_record 两个配置项
#   3. 调用 ddns_cloudTencent 程序, 由它调用腾讯云 API 更新 TXT 记录
#      TODO: 此步骤依赖 DDNS 程序 C++ 侧的 TXT 更新功能(尚未实现)。
#   4. 用 dig 轮询公共递归解析器, 确认 TXT 记录已生效后返回 0
#
# 当前设计保留 TXT 记录不删除, 因此不需要 cleanup hook。
# =============================================================
set -euo pipefail

# ---------- 路径配置 ----------
# 脚本与仓库目录结构相同时无需修改。
# 部署到服务器若路径不同, 可直接指定:  DDNS_DIR="/opt/ddns/src/x86"
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DDNS_DIR="${DDNS_DIR:-${SCRIPT_DIR}}"
CONFIG="${CONFIG:-${DDNS_DIR}/ddns_config.txt}"
DDNS_BIN="${DDNS_BIN:-${DDNS_DIR}/ddns_cloudTencent}"

# dig 验证参数
RESOLVER="${RESOLVER:-1.1.1.1}"    # 公共递归解析器, 绕过本地缓存
MAX_WAIT="${MAX_WAIT:-300}"        # 最长等待 TXT 生效时间(秒)
INTERVAL="${INTERVAL:-10}"         # 轮询间隔(秒)

# ---------- 检查 certbot 环境变量 ----------
if [ -z "${CERTBOT_DOMAIN:-}" ] || [ -z "${CERTBOT_VALIDATION:-}" ]; then
    echo "ERROR: 缺少 certbot 环境变量 CERTBOT_DOMAIN / CERTBOT_VALIDATION" >&2
    exit 1
fi

# ---------- 检查依赖与路径 ----------
[ -f "$CONFIG" ]   || { echo "ERROR: 配置文件不存在: $CONFIG" >&2;   exit 1; }
[ -x "$DDNS_BIN" ] || { echo "ERROR: 可执行文件不存在: $DDNS_BIN" >&2; exit 1; }
command -v dig >/dev/null 2>&1 || { echo "ERROR: 未安装 dig, 请先安装 dnsutils" >&2; exit 1; }

# ---------- 推导 _acme-challenge 子域名 ----------
DOMAIN_NAME="$(sed -n 's/^domain_name=\([^;]*\).*/\1/p' "$CONFIG" | tr -d '\r' | tr -d ' ')"
if [ -z "$DOMAIN_NAME" ]; then
    echo "ERROR: 无法从 $CONFIG 读取 domain_name" >&2
    exit 1
fi

# 泛域名 *.dearl.top 时 CERTBOT_DOMAIN 传的是根域名 dearl.top
if [ "$CERTBOT_DOMAIN" = "$DOMAIN_NAME" ]; then
    HOST_PART=""                                            # 根/泛域名 -> certbot_txt_acme 留空, 程序推导 _acme-challenge
    ACME_SUB="_acme-challenge"
elif [[ "$CERTBOT_DOMAIN" == *."$DOMAIN_NAME" ]]; then
    HOST_PART="${CERTBOT_DOMAIN%.$DOMAIN_NAME}"             # 如 video.dearl.top -> video
    ACME_SUB="_acme-challenge.$HOST_PART"
else
    echo "ERROR: $CERTBOT_DOMAIN 不属于 $DOMAIN_NAME, 无法处理" >&2
    exit 1
fi

echo "[hook] 域名=$CERTBOT_DOMAIN  验证记录=$ACME_SUB.$DOMAIN_NAME  值=$CERTBOT_VALIDATION"

# ---------- 写配置 ----------
# 契约: certbot_txt_acme   = 证书主域名的主机名部分(如 video; 根/泛域名留空)
#       certbot_txt_record = CERTBOT_VALIDATION 的值
# DDNS 程序读到 certbot_txt_record 非空时, 结合 certbot_txt_acme 推导
#   _acme-challenge.<acme> 并更新该 TXT 记录。
set_config() {
    local key="$1" val="$2"
    if grep -q "^${key}=" "$CONFIG"; then
        sed -i "s|^${key}=.*|${key}=${val};|" "$CONFIG"
    else
        printf '\n%s=%s;\n' "$key" "$val" >> "$CONFIG"
    fi
}
set_config "certbot_txt_acme"   "$HOST_PART"
set_config "certbot_txt_record" "$CERTBOT_VALIDATION"

# ---------- 调用 DDNS 程序更新 TXT 记录 ----------
# TODO: DDNS 程序 C++ 侧需实现: certbot_txt_record 非空时,
#       查询 _acme-challenge 记录并用 ModifyTXTRecord / CreateRecord 更新。
#       未实现前, 本步不会真正更新 TXT, 下面的 dig 验证会超时。
cd "$DDNS_DIR"
"$DDNS_BIN"

# ---------- 轮询确认 TXT 生效 ----------
TXT_NAME="${ACME_SUB}.${DOMAIN_NAME}"
DIG_TIMES=$(( MAX_WAIT / INTERVAL ))
for (( i = 1; i <= DIG_TIMES; i++ )); do
    if dig +short TXT "$TXT_NAME" @"$RESOLVER" 2>/dev/null | grep -Fq "\"${CERTBOT_VALIDATION}\""; then
        echo "[hook] OK: TXT 已生效  $TXT_NAME = \"$CERTBOT_VALIDATION\""
        exit 0
    fi
    echo "[hook] 等待 TXT 生效... (${i}/${DIG_TIMES})"
    sleep "$INTERVAL"
done

echo "ERROR: ${MAX_WAIT} 秒内 TXT 记录未生效: $TXT_NAME" >&2
exit 1
