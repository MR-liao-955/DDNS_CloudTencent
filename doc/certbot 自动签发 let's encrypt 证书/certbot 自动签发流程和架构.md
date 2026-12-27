> docker 添加映射证书路径


```bash
    docker run -d \
    --name jellyfin \
    --restart unless-stopped \
    -p 8051:8096 \
    -p 8052:8920 \
    -v /jellyfin/config:/config \
    -v /jellyfin/cache:/cache \
    -v /home/jellyfin-movie:/media1 \
    -v /home/jellyfin-tv:/media2 \
    -v /etc/letsencrypt:/certs:ro \
    nyanmisaka/jellyfin:latest

验证命令
    docker exec jellyfin ls -l /certs/live/dearl.top/
检查证书
    docker exec jellyfin \
    openssl x509 \
    -in /certs/live/dearl.top/fullchain.pem \
    -noout -subject -dates



```


> 配置自动续期后重启 jellyfin

```bash
    1. 创建 hook
    sudo nano /etc/letsencrypt/renewal-hooks/deploy/jellyfin-restart.sh

    2.写入
    #!/bin/bash

    docker restart jellyfin

    3. 设置权限
    sudo chmod +x /etc/letsencrypt/renewal-hooks/deploy/jellyfin-restart.sh
```


#### 修正 jellyfin 所用证书格式

```bash
    - jellyfin 需要 .pfx 证书文件，而不是 pem

    sudo mkdir -p /jellyfin/ssl

    sudo openssl pkcs12 -export \
        -out /jellyfin/ssl/jellyfin.pfx \
        -inkey /etc/letsencrypt/live/dearl.top/privkey.pem \
        -in /etc/letsencrypt/live/dearl.top/fullchain.pem \
        -passout pass:

    然后修改 Docker 启动参数，增加：
    -v /jellyfin/ssl:/certs:ro

    也就是改为如下:
    docker stop jellyfin
    docker rm jellyfin


    docker run -d \
        --name jellyfin \
        --restart unless-stopped \
        -p 8051:8096 \
        -p 8052:8920 \
        -v /jellyfin/config:/config \
        -v /jellyfin/cache:/cache \
        -v /home/jellyfin-movie:/media1 \
        -v /home/jellyfin-tv:/media2 \
        -v /jellyfin/ssl:/certs:ro \
        nyanmisaka/jellyfin:latest


```
- 后续证书续期自动重新生成 FPX。

```bash
    - 脚本放进 /etc/letsencrypt/renewal-hooks/deploy/jellyfin-restart.sh

    脚本内容如下
    ######################################

    #!/bin/bash
    set -e

    CERT_DIR="/etc/letsencrypt/live/dearl.top"
    PFX="/jellyfin/ssl/jellyfin.pfx"

    openssl pkcs12 -export \
        -out "$PFX" \
        -inkey "$CERT_DIR/privkey.pem" \
        -in "$CERT_DIR/fullchain.pem" \
        -passout pass:

    chmod 600 "$PFX"

    docker restart jellyfin

    ######################################

    - 提权
    sudo chmod 700 \
        /etc/letsencrypt/renewal-hooks/deploy/jellyfin-restart.sh

```
