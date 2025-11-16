# LogSystem
下面给你写一个 **专业、清晰、结构化的 README**，适合放在 GitHub 项目中，完整介绍你的日志系统，包括：

* 基于 RAII 的日志宏
* 支持 YAML 配置热更新
* 现代 C++17
* 自带 LogEvent / LogFormatter / Logger / Appender 结构
* 如何编译、安装、使用。

如果需要，我还可以继续为你补充架构图、示例图片、UML、API 文档等。

---

# **日志系统 README**

# Sunshine Logging System

一个基于 C++17 的轻量级、高性能、可热更新配置的日志系统。
支持多日志器、多 Appender、文件输出、终端输出、日志格式化、RAII 自动写日志、YAML 配置热加载。

---

##  特性（Features）

###  1. 现代 C++17 编写

使用智能指针、RAII、可变参数模板、`std::chrono`、`std::filesystem`。

###  2. RAII 日志宏

日志语句在作用域结束时自动写入，无需手动调用写入函数：

```cpp
SUNSHINE_LOG_INFO(logger) << "Hello " << user;
```

宏内部创建 `LogEventWrap`，析构时自动写日志。

### 3. YAML 配置热更新

支持使用 YAML 文件实时更新日志配置，例如：

* 修改日志级别
* 添加/删除 appender
* 修改输出文件名
* 修改日志格式

无需重启程序。

```yaml
loggers:
  root:
    level: INFO
    appenders:
      - type: File
        file: logs/app.log
        formatter: "%d{%H:%M:%S} [%p] %m%n"
```

系统会自动检测 YAML 变更并更新所有 Logger。

###  4. 多 Logger 体系

* root logger
* 用户自定义 logger
* 每个 logger 可以拥有多个 appender（终端、文件）

###  5. 灵活的格式化系统 LogFormatter

支持格式串，例如：

```
%d{%Y-%m-%d %H:%M:%S} [%p] [%t] %f:%l %m%n
```

格式项包括：

| 占位符    | 描述    |
| ------ | ----- |
| `%m`   | 日志消息  |
| `%p`   | 日志级别  |
| `%d{}` | 时间格式  |
| `%t`   | 线程 ID |
| `%f`   | 文件名   |
| `%l`   | 行号    |
| `%n`   | 换行符   |

---


#  使用方法

## **1. 初始化 logger**

```cpp
auto logger = sunshine::LoggerMgr::GetInstance()->getLogger("root");
```

## **2. 使用 RAII 宏写日志**

```cpp
SUNSHINE_LOG_INFO(logger) << "Program started";
SUNSHINE_LOG_ERROR(logger) << "Something went wrong: " << error;
```

最终会生成例如：

```
2025-11-17 18:22:31 [INFO] Program started
2025-11-17 18:22:31 [ERROR] Something went wrong: file not exist
```

---

#  配置热更新

## ① 写配置 config.yaml

```yaml
loggers:
  root:
    level: DEBUG
    appenders:
      - type: Stdout
        formatter: "%d{%H:%M:%S} [%p] %m%n"
      - type: File
        file: logs/run.log
        formatter: "%d{%Y-%m-%d %H:%M:%S} %m%n"
```

## ② 在程序中启用热更新

```cpp
sunshine::Config::LoadFromYaml("config.yaml");
sunshine::Config::StartAutoReload(2000); // 每 2 秒刷新一次
```


#  关键类介绍

| 类名             | 用途                         |
| -------------- | -------------------------- |
| `LogEvent`     | 表示一次日志事件（时间、线程ID、文件、行号、消息） |
| `LogEventWrap` | RAII 包装器，析构时写入日志           |
| `Logger`       | 代表一个日志器，支持多个 Appender      |
| `LogFormatter` | 解析并格式化日志输出                 |
| `Appender`     | 抽象基类，终端输出和文件输出             |
| `Config`       | 负责 YAML 配置加载与热更新           |

---

# 示例 main.cpp

```cpp
int main() {
    sunshine::Config::LoadFromYaml("config.yaml");
    sunshine::Config::StartAutoReload(2000);

    auto logger = sunshine::LoggerMgr::GetInstance()->getLogger("root");

    for (;;) {
        SUNSHINE_LOG_INFO(logger) << "heartbeat";
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
}
```

运行后你可以实时修改 config.yaml，日志会立刻改变格式、级别、输出方式。

---



