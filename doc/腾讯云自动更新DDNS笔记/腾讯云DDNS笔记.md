### 腾讯云更新DDNS

[toc]

> 概览

 腾讯云服务器要过期了，而且硬盘 80G 不够用, 带宽8M 虽然挺多,但是也就博客能用,考虑使用家用宽带的 IPv6.

 该项目不仅局限于x86, 亦适用于 Arm系列的 Linux, 但本人精力和能力有限, 仅仅提供适用我自己的架构的软件.


> 准备工作


~~VMware + ubuntu1804.6 + vscode ssh~~
```bash
软件部分: 版本 (当前版本依赖可能存在问题)
openssl  openssl-3.4.0
curl	curl-7.58.0

证据如下：(openssl 只支持到 1.1.1)
root@dearl_ubuntu1804:/home/workspace/DDNS_CloudTencent/src/x86/lib_src/curl-7.58.0/install_dir/bin# ls
curl  curl-config
root@dearl_ubuntu1804:/home/workspace/DDNS_CloudTencent/src/x86/lib_src/curl-7.58.0/install_dir/bin# ./curl --version
curl 7.58.0 (x86-unknown-none) libcurl/7.58.0 OpenSSL/1.1.1
Release-Date: 2018-01-24
Protocols: dict file ftp ftps gopher http https imap imaps pop3 pop3s rtsp smb smbs smtp smtps telnet tftp
Features: AsynchDNS IPv6 Largefile NTLM NTLM_WB SSL TLS-SRP UnixSockets HTTPS-proxy

```


```bash

已经使用
openssl  openssl-3.4.0
curl	curl-7.58.0
成功编译出程序。如果遇到版本问题自行 AI 解决吧。

```


> 展望

这个 DDNS 定时软件是给我的 pve(proxmox) 使用,
同时也是给香蕉派、泰山派使用。
pve 搭建 jellyfin 影音服务器用。
香蕉派搭建 wordpress 博客 && nextcloud 网盘
再买一个电视机盒子搞个音乐服务器


#### 一、x86 架构

##### 1. 编译环境搭建

- 安装 gcc  [参考博客](https://blog.csdn.net/qq_39366020/article/details/106434094)


- vscode 远程 ssh



##### 2. makefile 编写

- Makefile 编写步骤 (待更新, 自己看代码, 文档不想写)


##### 3. SDK 文档

curl 移植 https://cloud.tencent.com/developer/article/1932820
./configure --prefix=$PWD/install_dir --host=x86 CC=gcc CXX=g++

##### 4. 报错 (忘记记录了，反正能用)



###### 4.1 缺少 curl 库

- 编译现象，虽然

  ```bash
  root@dearl_ubuntu1804:/home/workspace/DDNS_CloudTencent/src/x86# make
  --------- Building the final binary ---------
  main.c:11:10: fatal error: curl/curl.h: No such file or directory
   #include "curl/curl.h"
            ^~~~~~~~~~~~~
  compilation terminated.
  Makefile:48: recipe for target 'bin/ddns_cloudTencent' failed
  make: *** [bin/ddns_cloudTencent] Error 1
  root@dearl_ubuntu1804:/home/workspace/DDNS_CloudTencent/src/x86#
  ```

- 解决办法 [参考地址](https://blog.icrystal.top/archives/10.html)

  1. 由于当前系统安装了 curl , 但是我并没有找到 curl/curl.h 的头文件。因此考虑重新编译一下 curl 的链接库，由于X86 不在乎这点内存和硬盘空间，因此编译成 静态链接库 libcurl

  - 安装 openssl 库
  1. cd /home/workspace/DDNS_CloudTencent/src/x86/lib_src
    mkdir install_dir

    ```bash
    ./Configure linux-x86_64 --prefix=/home/workspace/DDNS_CloudTencent/src/x86/lib_src/openssl-3.4.0/install_dir

    make
    make install
    ```

  - 安装 curl
    ```bash
        --prefix：指定安装路径。
      --enable-shared：编译动态库（.so）。
      --disable-static：禁用静态库（.a）。
      ./configure --prefix=/home/workspace/DDNS_CloudTencent/src/x86/lib_src/curl-7.58.0/install_dir --enable-shared --enable-static

      make
      make install

    ```






#### 二、arm 架构, 这里用的 arm64(泰山派) 和arm32 (电视机盒子+香蕉派 armv7l),

> 平台: bananapi-m3
>
> 芯片: 全痔 A83T
>
> 香蕉派系统镜像名: 2018-07-10-ubuntu-16.04-server-preview-bpi-m3-sd-emmc.img

```bash
交叉编译工具种类:

项目	实际环境
CPU 架构	ARMv7-A
Linux 位数	32 位
浮点 ABI	Hard-float（VFP registers）
C 库	glibc 2.23
GCC	5.4.0
目标三元组	arm-linux-gnueabihf

交叉编译工具 linaro gcc

arm 交叉编译工具链官网:
https://developer.arm.com/Downloads/-/Legacy%20Linaro%20GNU%20Toolchains

gcc 工具链选择 (实测能用):
gcc-linaro-6.5.0-2018.12-x86_64_arm-linux-gnueabihf

必须使用 gnueablihf 的版本。

备注: 使用 7.5 的工具链会出现 glib 的版本不匹配的问题。
```


##### 1. 交叉编译环境搭建

- 路径: armv7l/tools/toolchains



##### 2. 移植 curl 库, 移植 openssh, 移植 openssl, 移植 curl, 移植ssh(如需要)


> 移植总览(已完成):
>
> 1. 新增交叉编译工具链路径: 去 Arm 官网下载
>
> 2. armv7l 路径下修改 Makefile 使用交叉编译工具。
>
> 3. openssl 和 curl 修改交叉编译工具链路径。
>
> 4. 交叉编译工具的选型和兼容测试。 (改为静态库, 避免使用太多.so 库文件懒得放)
>
> 5. 源码依旧放在 x86 路径下，避免维护 2 套源码。
>
> - 改动文件: Makefile, lib_src, scripts(用于交叉编译 openssl和 curl 库)


- openssl 移植
```bash
    mkdir install_dir

    ./Configure linux-armv4 \
        --cross-compile-prefix=/home/workspace/DDNS_CloudTencent/src/armv7l/tools/toolchains/gcc-linaro-6.5.0-2018.12-x86_64_arm-linux-gnueabihf/bin/arm-linux-gnueabihf- \
        --prefix=/home/workspace/DDNS_CloudTencent/src/armv7l/lib_src/openssl-3.4.0/install_dir \
        --openssldir=/home/workspace/DDNS_CloudTencent/src/armv7l/lib_src/openssl-3.4.0/ssl \
        no-shared

    make
    make install

```

- curl 移植

> ./configure 含义解释:
>
>      --prefix：指定安装路径。
>
>      --enable-shared：编译动态库（.so）。
>
>      --disable-static：禁用静态库（.a）。


```bash


# 交叉编译工具链前缀：替换成实际存在的路径
export CROSS_COMPILE=/home/workspace/DDNS_CloudTencent/src/armv7l/tools/toolchains/gcc-linaro-6.5.0-2018.12-x86_64_arm-linux-gnueabihf/bin/arm-linux-g
nueabihf-

export CC="${CROSS_COMPILE}gcc"
export CXX="${CROSS_COMPILE}g++"
export AR="${CROSS_COMPILE}ar"
export RANLIB="${CROSS_COMPILE}ranlib"
export STRIP="${CROSS_COMPILE}strip"

# ARM 版依赖库目录
export OPENSSL_DIR=/home/workspace/DDNS_CloudTencent/src/armv7l/lib_src/openssl-3.4.0/install_dir
export CURL_DIR=/home/workspace/DDNS_CloudTencent/src/armv7l/lib_src/curl-7.58.0/install_dir


./configure \
		--build=x86_64-pc-linux-gnu \
		--host=arm-linux-gnueabihf \
		--prefix="$CURL_DIR" \
		--with-ssl="$OPENSSL_DIR" \
		--with-ca-bundle=/etc/ssl/certs/ca-certificates.crt \
    	--with-ca-path=/etc/ssl/certs \
		--enable-shared \
		--enable-static \
		--disable-ldap \
		--disable-ldaps \
		--without-zlib \
		CC="$CC" \
		AR="$AR" \
		RANLIB="$RANLIB" \
    	LIBS="-ldl -lpthread"


make

make install

```
###### 3. MISC (杂项)

- 香蕉派连 wifi 命令行
  ```bash
  nmcli device status
  sudo nmcli radio wifi on
  nmcli device wifi list
  sudo nmcli device wifi connect "你的WiFi名称" password "你的WiFi密码"
  nmcli connection show --active
  ```

- 香蕉派挂载 U盘, ntfs 格式
  ```bash
    #自己问 AI, 不过可以直接试试下方的方法。我也是问 AI 的

    sudo apt install exfat-fuse exfat-utils
    sudo mkdir -p /mnt/usb
    sudo mount -t exfat-fuse /dev/sda1 /mnt/us
  ```



#### 三、程序部分

(文档待更新,敬请期待)

##### 1. linux 获取本地 IP 地址
- 通过 getifaddrs 函数来获取 IPv4/6 地址 [参考地址方法5](https://blog.csdn.net/zhongmushu/article/details/89944990)
```cpp
    #include <stdio.h>
    #include <sys/types.h>
    #include <ifaddrs.h>
    #include <netinet/in.h>
    #include <string.h>
    #include <arpa/inet.h>


    struct ifaddrs * ifAddrStruct=NULL;
    struct ifaddrs * ifa=NULL;
    void * tmpAddrPtr=NULL;

    getifaddrs(&ifAddrStruct); // 获取 IPv6地 址


````


- 获取公网 IP

  > 参考地址: https://www.mebi.me/1766


### ssl 证书申请

> 通过 certbot 申请 let's encrypt 证书

- 使用 snap 安装 certbot
  ```bash
  sudo snap install --classic certbot

  sudo ln -s /snap/bin/certbot /usr/bin/certbot

  ```

- 手动申请证书进行测试
  ```bash
  # 执行命令
  sudo certbot certonly \
    --manual \
    --preferred-challenges dns \
    -d server.dearl.top

  # 需要在域名解析手动添加一个 TXT 记录。
  参考如下
  _acme-challenge.server
  TXT
  默认
  MbSqsemRHGAL6N03662rTFddAmp8J6iJTiiMQWD7GVQ


  # 几个重要路径:
  证书存放路径: /etc/letsencrypt/live/server.dearl.top/fullchain.pem

  私钥路径: /etc/letsencrypt/live/server.dearl.top/privkey.pem

  程序路径 /usr/bin/certbot  (软连接)
  root@dearl-server:/usr/bin# ll certbot
  lrwxrwxrwx 1 root root 17 Nov  8 22:12 certbot -> /snap/bin/certbot*


  ```


- 整体思路
  ```bash
  1. certbot 自动检查是否需要更新证书。
  2. 如果需要更新，它会启用 Auth Hook,调用我们写的脚本。
  3. 脚本中将 TXT 环境变量写入到 DDNS 的配置文件中，
  4. 脚本调用 DDNS 程序， DDNS 程序需要判断是否 TXT 要更新。
    DDNS 程序的代码需要修改，新增 TXT 判断
  5. 脚本中使用 dig 命令检查 TXT (非本地缓存) 是否为对应值。
  6. 如果是对应值就 Auth Hook 返回，并继续执行 certbot
  7. certbot 如果更新成功那就行。。

  ```




