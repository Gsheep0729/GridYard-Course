/**
* @file    SingleFileRequest.h
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   单文件请求准入
*
* 对传输请求增加单文件范围和严格字段校验，避免无效请求进入确认界面。
*/

#pragma once

#include <string_view>

// 检查单文件请求的字段、长度、文件名和摘要
bool validSingleFileRequest(std::string_view request);
