#!/bin/bash
# =============================================================
# certbot 首次颁发证书脚本 (DNS-01 / TXT 验证, 通过 auth hook 更新腾讯云 DNSPod)
#
# 说明:
#   运行一次, 自动完成:
#     ACME 账号注册 -> auth hook 写入 TXT 记录 -> Let's Encrypt 验证 -> 下载安装证书
#   之后的续期交给 `sudo certbot renew`(由 certbot.timer 每天自动检查)。
#   首次签发时的 hook 参数会存入 /etc/letsencrypt/renewal/<证书名>.conf, renew 自动复用。
#
# 前置条件:
#   1. certbot 已安装 (sudo snap install --classic certbot)
#   2. certbot_autoHook_script.sh 已就绪并可用
#   3. DDNS 程序已实现 TXT 更新功能
#      (否则 auth hook 的 dig 验证会超时, 本次签发将失败)
#   4. 泛域名只能走 DNS-01, 不需要开放 80/443 端口
#
# 用法:
#   sudo ./certbot_1st_time_apply_cert.sh             # 正式签发
#   sudo ./certbot_1st_time_apply_cert.sh --dry-run   # 演练, 不实际签发证书
# =============================================================
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
AUTH_HOOK="${AUTH_HOOK:-${SCRIPT_DIR}/certbot_autoHook_script.sh}"

# ---------- 可配置项 ----------
# 联系邮箱: 首次注册 ACME 账号用。
# 已有账号 / 不想留邮箱: 留空即可, 自动使用 --register-unsafely-without-email
EMAIL="${EMAIL:-}"

# 证书覆盖的域名。按需修改:
#   单个子域名:  DOMAINS=( -d video.dearl.top )
#   泛域名:      DOMAINS=( -d '*.dearl.top' -d dearl.top )
DOMAINS=( -d '*.dearl.top' -d dearl.top )

# 证书名称(也是后续 renew 用的名称), 默认取根域名
CERT_NAME="${CERT_NAME:-dearl.top}"

# ---------- 演练模式 ----------
DRY_RUN=""
if [[ "${1:-}" == "--dry-run" ]]; then
    DRY_RUN="--dry-run"
    echo ">>> 演练模式: 只测试流程, 不会签发真实证书"
fi

# ---------- 检查依赖 ----------
[ -x "$AUTH_HOOK" ]  || { echo "ERROR: auth hook 不存在: $AUTH_HOOK" >&2;  exit 1; }
command -v certbot >/dev/null 2>&1 || { echo "ERROR: 未安装 certbot" >&2; exit 1; }

# ---------- 组装命令 ----------
SUDO_CMD=()
if [ "$(id -u)" -ne 0 ]; then
    SUDO_CMD=(sudo)
fi

CMD=( "${SUDO_CMD[@]}" certbot certonly
    --manual
    --preferred-challenges dns
    --manual-auth-hook "$AUTH_HOOK"
    --non-interactive
    --agree-tos
    --cert-name "$CERT_NAME"
)

if [ -n "$EMAIL" ]; then
    CMD+=( --email "$EMAIL" )
else
    CMD+=( --register-unsafely-without-email )
fi

CMD+=( "${DOMAINS[@]}" )
if [ -n "$DRY_RUN" ]; then
    CMD+=( "$DRY_RUN" )
fi

# ---------- 执行 ----------
echo ">>> 执行: ${CMD[*]}"
"${CMD[@]}"

echo
echo "OK: 证书已签发。"
echo "  证书文件: /etc/letsencrypt/live/$CERT_NAME/fullchain.pem"
echo "  私钥文件: /etc/letsencrypt/live/$CERT_NAME/privkey.pem"
echo "  续期:     sudo certbot renew   (certbot.timer 默认每天自动检查)"
