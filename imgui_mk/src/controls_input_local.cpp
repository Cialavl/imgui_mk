module;

#include <imgui.h>

module mkui;

import std;
import :types;
import :controls_input;

// controls_input 分区的原生补齐实现。
//
// TextEditData 没有公开的「替换缓冲」入口：动态字符串输入在原生 CallbackResize
// 事件里把 std::string 扩容后，必须让原生编辑状态改用新的 data() 指针，否则后续
// 写入会落在已释放的旧缓冲上。这里直接写回调数据的 Buf 字段，与旧头文件
// stringTextCallback 里 `data->Buf = owner->text.data();` 的行为等价。

namespace Mk::wg2::detail {

void textEditSetBuffer(TextEditData& data, char* buf) {
	if (auto* native = static_cast<ImGuiInputTextCallbackData*>(data.native())) native->Buf = buf;
}

} // namespace Mk::wg2::detail
