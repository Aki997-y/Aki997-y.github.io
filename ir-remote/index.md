---
title: 红外灯 iPhone 遥控
nav_exclude: true
---

# 用 iPhone 控制红外遥控灯

iPhone 本身**没有红外发射器**，网页也无法直接发红外。所以需要一个十几块钱的小盒子当「翻译」：

```
iPhone（网页 App） ──Wi‑Fi──▶ ESP8266 + 红外发射管 ──红外──▶ 灯
```

这个小盒子自己提供网页，iPhone 打开后「添加到主屏幕」就像一个 App。它还能**学习**你现有遥控器的按键，所以不用管灯是什么牌子、什么红外协议。

👉 [先看看界面（演示模式）](app/?demo)

---

## 1. 需要买的东西（约 15–25 元）

| 零件 | 说明 |
|---|---|
| Wemos D1 mini（ESP8266） | 主控板，带 USB，NodeMCU 也行 |
| 940nm 红外发射管 ×1–2 | 5mm 的，发射距离更远可以买两个串联 |
| VS1838B 红外接收头 | 用来学习原遥控器的按键 |
| S8050（或 2N2222）NPN 三极管 | 驱动发射管，没有它发射距离只有几十厘米 |
| 电阻 1kΩ ×1、33Ω ×1 | |
| 面包板 + 杜邦线、USB 线和充电头 | |

> 懒得焊接：淘宝搜「ESP8266 红外 万能遥控 模块」，有把这些都做好的成品板（注意确认发射脚是 GPIO4、接收脚是 GPIO14，不是的话在代码开头改一下引脚号即可）。

## 2. 接线

```
D1 mini                    红外接收头 VS1838B（正面朝自己，从左到右 OUT GND VCC）
  3V3  ──────────────────── VCC
  G    ──────────────────── GND
  D5 (GPIO14) ───────────── OUT

D1 mini                    红外发射
  5V ──── 33Ω ──── 红外发射管长脚(+)
                   红外发射管短脚(−) ──── 三极管 C（集电极）
  D2 (GPIO4) ── 1kΩ ────────────────────── 三极管 B（基极）
  G  ───────────────────────────────────── 三极管 E（发射极）
```

S8050 平面朝自己、引脚朝下，从左到右一般是 **E B C**（不同厂家可能不同，以卖家资料为准）。

## 3. 刷固件

1. 安装 [Arduino IDE](https://www.arduino.cc/en/software)。
2. 「文件 → 首选项 → 附加开发板管理器网址」填入
   `https://arduino.esp8266.com/stable/package_esp8266com_index.json`，
   然后在「开发板管理器」里安装 **esp8266**。
3. 「库管理器」里搜索安装 **IRremoteESP8266**。
4. 下载本目录下的 [`firmware/IrLightRemote`](https://github.com/Aki997-y/Aki997-y.github.io/tree/main/ir-remote/firmware/IrLightRemote) 文件夹（`IrLightRemote.ino` 和 `webui.h` 两个文件要放在同一个名为 `IrLightRemote` 的文件夹里），用 Arduino IDE 打开 `IrLightRemote.ino`。
5. 开发板选 **LOLIN(WEMOS) D1 R2 & mini**，选好端口，点「上传」。

（用 ESP32 也可以：开发板管理器安装 esp32，选 ESP32 Dev Module 即可，引脚号相同。）

## 4. 连上 Wi‑Fi

1. 通电后，iPhone 的 Wi‑Fi 列表里会出现 **IR-Remote-Setup**，密码 `12345678`。
2. 连上后一般会自动弹出页面（没弹出就用 Safari 打开 `http://192.168.4.1`）。
3. 点页面底部「Wi‑Fi 设置」，填家里的 Wi‑Fi 名称和密码，保存。设备会重启。

> ESP8266 只支持 **2.4GHz** Wi‑Fi。如果家里路由器 2.4G/5G 合一，一般也没问题。

如果之后连不上家里 Wi‑Fi（比如改了密码），它会自动重新开出 IR-Remote-Setup 热点，重复上面步骤即可。

## 5. 在 iPhone 上使用

1. iPhone 连回家里 Wi‑Fi，用 **Safari** 打开 **http://irlight.local**
   （打不开的话，在路由器管理页里找到名为 irlight 的设备的 IP，直接输入 IP）。
2. 点 Safari 底部「分享」→「**添加到主屏幕**」。以后点桌面上的「灯控」图标就行。
3. 点「＋ 学习新按键」，把原来的遥控器对着接收头（5–20 厘米）按一下想要的键，
   起个名字保存。开灯、关灯、调亮、调暗……一个个学进去。
4. 点按键就会发出红外。把小盒子放在**能直线看到灯的接收窗**的位置。

右上角「编辑」可以改名、删除、调整按键顺序。

## 常见问题

- **学习时一直没反应**：检查接收头接线（OUT/GND/VCC 顺序），遥控器电池，或换个距离。打开 Arduino IDE 串口监视器（115200）能看到「学到：...」的日志。
- **点了按键灯没反应**：先用手机相机对着红外发射管拍，点按键时屏幕里应能看到发射管闪紫光。看得到但灯不动 → 距离太远/角度不对，或者需要加三极管；看不到 → 检查发射管正负极和接线。
- **灯的遥控器是 2.4G/蓝牙的，不是红外**：手机相机对着原遥控器前端拍，按键时看不到闪光就不是红外，这个方案不适用。
- **为什么不直接放在 GitHub Pages 上用**：Pages 是 https，浏览器不允许 https 网页去访问家里局域网里的 http 设备，所以网页由小盒子自己提供。本站上的只是演示。
- **在外面也想控制**：只能在家里 Wi‑Fi 下用。要远程控制可以考虑接入 Home Assistant，或者用支持 Apple 家庭的成品红外遥控器。

## 文件说明

| 路径 | 说明 |
|---|---|
| `app/index.html` | 网页 App 源码（也可在电脑上直接打开看演示） |
| `firmware/IrLightRemote/IrLightRemote.ino` | ESP8266 / ESP32 固件 |
| `firmware/IrLightRemote/webui.h` | 由 `tools/build_webui.py` 从 `app/` 自动生成，刷固件需要它 |
| `firmware/platformio.ini` | 可选，用 PlatformIO 编译 |
