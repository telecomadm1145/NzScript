#pragma once
#include <vector>
#include <string>
#include <set>
#include <stack>
#include <stdexcept>
#include <stack>
#include "ScriptVariant.h"
#include "ScriptContext.h"
#include "ScriptIr.h"

#include "asmjit/src/asmjit/asmjit.h"

using namespace asmjit;

// This impls a simple stack.
class SimpStack {
	Variant blank_val{};

public:
	Variant* ptr = 0;
	/// <summary>
	/// 传入的参数
	/// </summary>
	size_t bp = 0;
	/// <summary>
	/// 本地变量
	/// </summary>
	size_t bp2 = 0;
	size_t sp = 0;
	size_t max;
	/// <summary>
	/// 新建一个栈
	/// </summary>
	SimpStack() {
		clear_and_resize(4096);
	}
	/// <summary>
	/// 清理栈
	/// </summary>
	~SimpStack() {
		delete[] ptr;
	}
	/// <summary>
	/// 重置并分配指定大小的栈
	/// </summary>
	/// <param name="sz">栈大小</param>
	void clear_and_resize(size_t sz) {
		if (ptr != nullptr)
			delete[] ptr;
		max = sz;
		sp = 0;
		ptr = new Variant[max];
	}
	/// <summary>
	/// 重置SP到指定值
	/// </summary>
	/// <param name="sz">SP的新值</param>
	void reset(size_t sz) {
		sp = sz;
	}
	void clear() {
		sp = 0;
	}
	Variant top() {
		if (sp == 0)
			return blank_val;
		return ptr[--sp];
	}
	Variant top_r() {
		if (sp == 0)
			return blank_val;
		Variant v = ptr[--sp];
		return v;
	}
	Variant& top_p() {
		if (sp == 0)
			return blank_val = {};
		return ptr[sp - 1];
	}
	Variant& operator[](size_t i) {
		return ptr[i];
	}
	void pop() {
		sp--;
	}
	void push(const Variant& v) {
		ptr[sp++] = v;
		if (sp >= max)
			throw std::runtime_error("Stack overflow.");
	}
	Variant& get_arg(size_t i) {
		if (bp + i >= bp2 - 3)
			throw std::runtime_error("Invalid operation. (Argument doesn't exist; caller's mistake)");
		return ptr[bp + i];
	}
	Variant& get_local(size_t i) {
		return ptr[bp2 + i];
	}
	Variant& get_lr() {
		return ptr[bp2 - 1]; // Linked address
	}
	Variant& get_last_bp2() {
		return ptr[bp2 - 2]; // 上一个 Base Pointer(2)
	}
	Variant& get_last_bp() {
		return ptr[bp2 - 3]; // 上一个 Base Pointer
	}
	bool can_pop_frame() {
		return bp2 >= 3;
	}
	/// <summary>
	/// 弹出栈帧，并返回跳转的PC
	/// </summary>
	/// <returns>PC</returns>
	size_t pop_frame() {
		auto lr = get_lr().Pointer;
		// 重置栈指针
		sp = bp;
		bp = get_last_bp().Pointer;
		bp2 = get_last_bp2().Pointer;
		return lr;
	}
	size_t size() {
		return sp;
	}
	Variant* begin() {
		return &ptr[0];
	}
	Variant* end() {
		return &ptr[sp];
	}
};
namespace ir {
	class Interpreter {
	public:
		Interpreter(Module* mod)
			: Mod(mod) {}

		auto OpOr(const auto& a, const auto& b) {
			return a || b;
		}
		auto OpAnd(const auto& a, const auto& b) {
			return a && b;
		}

		Variant Run(ScriptContext& ctx) {
			// Find 'main' function
			CurrentFunction = nullptr;
			for (auto& func : Mod->Functions) {
				if (func.Name == "main") {
					CurrentFunction = &func;
					break;
				}
			}
			if (!CurrentFunction) throw std::runtime_error("No main function.");

			PC = 0;

			// Main loop
			while (PC < CurrentFunction->Bytes.size()) {
				// auto p = PC;
				// DecodeAsm(p);
				auto opc = static_cast<Opcode>(CurrentFunction->Bytes[PC++]);
				switch (opc) {
				case OP_Add:
					Stack.push(Stack.top() + Stack.top());
					break;
				case OP_Sub:
					Stack.push(Stack.top() - Stack.top());
					break;
				case OP_Div:
					Stack.push(Stack.top() / Stack.top());
					break;
				case OP_Mul:
					Stack.push(Stack.top() * Stack.top());
					break;
				case OP_Or:
					Stack.push(OpOr(Stack.top(), Stack.top()));
					break;
				case OP_And:
					Stack.push(OpAnd(Stack.top(), Stack.top()));
					break;
				case OP_Band:
					Stack.push(Stack.top() & Stack.top());
					break;
				case OP_Bor:
					Stack.push(Stack.top() | Stack.top());
					break;
				case OP_Xor:
					Stack.push(Stack.top() ^ Stack.top());
					break;
				case OP_Dup:
					Stack.push(Stack.top_p());
					break;
				case OP_GetProp: {
					Variant obj = Stack.top();
					auto& str = Mod->Strings[Read<UImm4>(CurrentFunction->Bytes, PC)];
					if (obj.Type == Variant::DataType::Object) {
						auto obj2 = obj.Object;
						if (obj2->GetType() == typeid(ScriptObject)) {
							auto obj3 = (ScriptObject*)obj2;
							Stack.push(obj3->Get(str));
						}
						else
							throw std::runtime_error("Left must be object.");
					}
					else
						throw std::runtime_error("Left must be object.");
				} break;
				case OP_SetProp: {
					Variant right = Stack.top();
					Variant obj = Stack.top();
					auto& str = Mod->Strings[Read<UImm4>(CurrentFunction->Bytes, PC)];
					if (obj.Type == Variant::DataType::Object) {
						auto obj2 = obj.Object;
						if (obj2->GetType() == typeid(ScriptObject)) {
							auto obj3 = (ScriptObject*)obj2;
							obj3->Set(str, right);
							Stack.push(right);
						}
						else
							throw std::runtime_error("Left must be object.");
					}
					else
						throw std::runtime_error("Left must be object.");
				} break;
				case OP_GetIndex: {
					Variant index = Stack.top();
					Variant obj = Stack.top();
					if (obj.Type == Variant::DataType::Object) {
						Stack.push(((ScriptArray*)obj.Object)->Get(script_cast<long long>(index)));
					}
					else
						throw std::runtime_error("Left must be array.");
				} break;
				case OP_SetIndex: {
					Variant index = Stack.top();
					Variant right = Stack.top();
					Variant obj = Stack.top();
					if (obj.Type == Variant::DataType::Object) {
						((ScriptArray*)obj.Object)->Set(script_cast<long long>(index), right);
						Stack.push(right);
					}
					else
						throw std::runtime_error("Left must be array.");
				} break;
				case OP_Int32:
					Stack.push(script_cast<Imm4>(Stack.top()));
					break;
				case OP_Int64:
					Stack.push(script_cast<Imm8>(Stack.top()));
					break;
				case OP_Float:
					Stack.push(script_cast<float>(Stack.top()));
					break;
				case OP_Double:
					Stack.push(script_cast<double>(Stack.top()));
					break;
				case OP_String:
					Stack.push({ ctx.gc, Mod->Strings[script_cast<int>(Stack.top())].c_str() });
					break;
				case OP_Ret: {
					auto v = Stack.top();
					if (!Stack.can_pop_frame())
						return v;

					// Restore context
					auto oldFuncPtr = Stack.ptr[Stack.bp2 - 4].Pointer;
					auto oldClosurePtr = Stack.ptr[Stack.bp2 - 5].Object;

					PC = Stack.pop_frame();
					CurrentFunction = (Function*)oldFuncPtr;
					CurrentClosure = (ScriptClosure*)oldClosurePtr;

					Stack.push(v);
				} break;
				case OP_RetNull: {
					if (!Stack.can_pop_frame())
						return {};

					// Restore context
					auto oldFuncPtr = Stack.ptr[Stack.bp2 - 4].Pointer;
					auto oldClosurePtr = Stack.ptr[Stack.bp2 - 5].Object;

					PC = Stack.pop_frame();
					CurrentFunction = (Function*)oldFuncPtr;
					CurrentClosure = (ScriptClosure*)oldClosurePtr;

					Stack.push({});
				} break;
				case OP_Brk:
					return {};
				case OP_Err:
					throw std::runtime_error("Soft break");
				case OP_Call: {
					auto count = Read<Imm1>(CurrentFunction->Bytes, PC);
					auto left = Stack.top();

					// Handle Closure
					if (left.Type == Variant::DataType::Closure) {
						auto* closure = (ScriptClosure*)left.Object;

						// Push call frame
						auto rbp = Stack.sp - count;

						Variant v{};
						v.Type = Variant::DataType::Ptr;

						// Push CurrentClosure (to restore it)
						v.Object = CurrentClosure;
						Stack.push(v); // At bp2 - 5

						// Push CurrentFunction (to restore it)
						v.Pointer = (size_t)CurrentFunction;
						Stack.push(v); // At bp2 - 4

						v.Pointer = Stack.bp;
						Stack.push(v); // At bp2 - 3

						v.Pointer = Stack.bp2;
						Stack.push(v); // At bp2 - 2

						v.Type = Variant::DataType::ReturnPC;
						v.Pointer = PC;
						Stack.push(v); // At bp2 - 1

						Stack.bp = rbp;
						Stack.bp2 = Stack.sp;

						CurrentClosure = closure;
						// Use index to lookup function (safe with deque)
						CurrentFunction = &Mod->Functions[closure->FunctionIndex];
						PC = 0;
						break;
					}

					if (left.Type == Variant::DataType::Null)
						throw std::exception("Call on a null object.");
					if (left.Type == Variant::DataType::InternMethod) {
						std::vector<Variant> variants;
						variants.resize(count);
						auto sz = Stack.size() - count;
						std::copy(Stack.begin() + (sz), Stack.end(), variants.begin());
						Stack.reset(sz);
						Stack.push(left.InternMethod(ctx, variants));
						break;
					}
					throw std::exception("Left is not Callable.");
				} break;
				case OP_PushI4_0:
					Stack.push(0);
					break;
				case OP_PushI4_1:
					Stack.push(1);
					break;
				case OP_PushFuncPtr: {
					// Disabled in favor of closures
					throw std::runtime_error("OP_PushFuncPtr not supported in new model. Use OP_MakeClosure.");
				} break;
				case OP_PushI4:
					Stack.push(Read<Imm4>(CurrentFunction->Bytes, PC));
					break;
				case OP_PushI8:
					Stack.push(Read<Imm8>(CurrentFunction->Bytes, PC));
					break;
				case OP_PushFP4:
					Stack.push(Read<float>(CurrentFunction->Bytes, PC));
					break;
				case OP_PushFP8:
					Stack.push(Read<double>(CurrentFunction->Bytes, PC));
					break;
				case OP_PushStr:
					Stack.push({ ctx.gc, Mod->Strings[Read<UImm4>(CurrentFunction->Bytes, PC)].c_str() });
					break;
				case OP_PushNull:
					Stack.push({});
					break;
				case OP_PushGlobalVar:
					Stack.push(ctx.LookupGlobal(Mod->Strings[Read<UImm4>(CurrentFunction->Bytes, PC)]));
					break;
				case OP_StoreGlobalVar:
					ctx.SetGlobalVar(Mod->Strings[Read<UImm4>(CurrentFunction->Bytes, PC)], Stack.top_p());
					break;
				case OP_PushArg:
					Stack.push(Stack.get_arg(Read<Imm1>(CurrentFunction->Bytes, PC)));
					break;
				case OP_StoreArg:
					Stack.get_arg(Read<Imm1>(CurrentFunction->Bytes, PC)) = Stack.top_p();
					break;
				case OP_PushLocalI1:
					Stack.push(Stack.get_local(Read<Imm1>(CurrentFunction->Bytes, PC)));
					break;
				case OP_PushLocalI4:
					Stack.push(Stack.get_local(Read<UImm4>(CurrentFunction->Bytes, PC)));
					break;
				case OP_StoreLocalI1:
					Stack.get_local(Read<Imm1>(CurrentFunction->Bytes, PC)) = Stack.top_p();
					break;
				case OP_StoreLocalI4:
					Stack.get_local(Read<UImm4>(CurrentFunction->Bytes, PC)) = Stack.top_p();
					break;
				case OP_Pop:
					Stack.pop();
					break;
				case OP_Popn: {
					auto v = Read<Imm1>(CurrentFunction->Bytes, PC);
					for (int i = 0; i < v; ++i) {
						Stack.pop();
					}
				} break;
				case OP_PushN: {
					auto v = Read<Imm1>(CurrentFunction->Bytes, PC);
					for (int i = 0; i < v; ++i) {
						Stack.push({});
					}
				} break;
				case OP_Neg:
					Stack.push(-Stack.top());
					break;
				case OP_Not:
					Stack.push(!Stack.top());
					break;
				case OP_Bnot:
					Stack.push(~Stack.top());
					break;
				case OP_Inc:
					Stack.push(Stack.top() + Variant{ 1 });
					break;
				case OP_Dec:
					Stack.push(Stack.top() - Variant{ 1 });
					break;
				case OP_Equ:
					Stack.push(Stack.top() == Stack.top());
					break;
				case OP_Neq:
					Stack.push(Stack.top() != Stack.top());
					break;
				case OP_Gt:
					Stack.push(Stack.top() > Stack.top());
					break;
				case OP_Ge:
					Stack.push(Stack.top() >= Stack.top());
					break;
				case OP_Lt:
					Stack.push(Stack.top() < Stack.top());
					break;
				case OP_Le:
					Stack.push(Stack.top() <= Stack.top());
					break;
				case OP_Jmp:
					PC += Read<Imm4>(CurrentFunction->Bytes, PC);
					break;
				case OP_Jz: {
					auto v = Read<Imm4>(CurrentFunction->Bytes, PC);
					if (Stack.top()) {
						PC += v;
					}
				} break;
				case OP_Jnz: {
					auto v = Read<Imm4>(CurrentFunction->Bytes, PC);
					if (!Stack.top()) {
						PC += v;
					}
				} break;
				case OP_Nop:
					break;
				case OP_Throw:
					throw std::runtime_error(Stack.top().ToString());
				case OP_MakeClosure: {
					int funcIdx = Read<Imm4>(CurrentFunction->Bytes, PC);
					int capCount = Read<unsigned char>(CurrentFunction->Bytes, PC);
					auto* closure = new ScriptClosure(ctx.gc, funcIdx);
					std::vector<Variant> caps(capCount);
					for(int i = capCount - 1; i >= 0; i--) {
						caps[i] = Stack.top();
						Stack.pop();
					}
					for(auto& c : caps) closure->AddCapture(c);

					Variant v;
					v.Type = Variant::DataType::Closure;
					v.Object = closure;
					Stack.push(v);
				} break;
				case OP_LoadCapture: {
					int idx = Read<unsigned char>(CurrentFunction->Bytes, PC);
					if (!CurrentClosure) throw std::runtime_error("Not in a closure.");
					if (idx >= CurrentClosure->Captures.size()) throw std::runtime_error("Capture index out of bounds.");
					Stack.push(CurrentClosure->Captures[idx]);
				} break;
				case OP_New: {
					auto count = Read<Imm1>(CurrentFunction->Bytes, PC);

					// Arguments are on stack: Arg1, Arg2... ArgN
					// Below that: Constructor

					// This mimics OP_Call logic but with object creation
					auto ctorVar = Stack.ptr[Stack.sp - count - 1]; // Peek constructor

					if (ctorVar.Type == Variant::DataType::Closure) {
						auto* closure = (ScriptClosure*)ctorVar.Object;

						// Create new Object
						auto* newObj = new ScriptObject(ctx.gc);
						Variant objVar;
						objVar.Type = Variant::DataType::Object;
						objVar.Object = newObj;

						// Replace Constructor on Stack with 'this' (newObj)?
						// Standard JS new: 'this' is passed as context.
						// Our calling convention doesn't have explicit 'this'.
						// It is usually 'arg 0' or implicit?
						// In my ClassStatement implementation, I assumed 'this' is available.
						// So I should pass 'newObj' as a hidden argument?

						// Let's assume we insert 'newObj' as the first argument (Arg 0).
						// But existing arguments are already pushed.
						// We need to shift them? Or assume 'new' call pushed 'newObj' beforehand? No.

						// I will pass 'newObj' as an extra argument at the beginning.
						// Stack: [Ctor] [Arg1] ... [ArgN]
						// Goal Stack Frame: [Args...] [OldBP]...

						// If I insert 'newObj' at [Ctor] position?
						// Stack: [newObj] [Arg1] ... [ArgN]
						// Then Call.

						// BUT 'Ctor' is needed to know where to jump.
						// We extracted 'closure'.

						// So:
						// 1. Extract closure from [sp - count - 1].
						// 2. Overwrite [sp - count - 1] with `newObj`.
						// 3. Increment 'count' (arg count) by 1. (Make 'this' be Arg 0)
						// 4. Perform Call logic.

						Stack.ptr[Stack.sp - count - 1] = objVar;
						count++;

						// Perform Call (Copy-paste OP_Call logic mostly)

						auto rbp = Stack.sp - count;

						Variant v{};
						v.Type = Variant::DataType::Ptr;

						v.Object = CurrentClosure;
						Stack.push(v);

						v.Pointer = (size_t)CurrentFunction;
						Stack.push(v);

						v.Pointer = Stack.bp;
						Stack.push(v);

						v.Pointer = Stack.bp2;
						Stack.push(v);

						v.Type = Variant::DataType::ReturnPC;
						v.Pointer = PC;
						Stack.push(v);

						Stack.bp = rbp;
						Stack.bp2 = Stack.sp;

						CurrentClosure = closure;
						CurrentFunction = &Mod->Functions[closure->FunctionIndex];
						PC = 0;

						// Important: Constructor usually returns 'this' implicitly, unless it returns an object.
						// Our `OP_Ret` returns whatever stack top is.
						// We need wrapper logic to ensure 'this' is returned?
						// Or just return `newObj`?
						// If constructor returns null, we should return `newObj`.
						// If it returns object, return that.
						// This requires `OP_New` special return handling which is hard here (we just jumped).
						// Instead, we can inject code in constructor to return `this`?
						// Or just assume constructor returns `this`.

						// I'll assume constructor returns `this` or I pushed `newObj` so it is available.
						// Actually, `newObj` is Arg 0.
						// If I don't force return `this`, user must `return this`.
						// My generated ClassStatement doesn't `return this`.

						// Let's modify `ClassStatement` to append `return this`?
						// Easier than hacking runtime.

					} else {
						throw std::exception("Constructor is not a closure.");
					}
				} break;
				default:
					throw std::runtime_error("Invalid opcode");
				}
			}
			return {};
		}
		size_t GetPC() {
			return PC;
		}

	public:
		template <typename T>
		static T Read(const std::vector<char>& bytes, size_t& pc) {
			T value;
			memcpy(&value, &bytes[pc], sizeof(T));
			pc += sizeof(T);
			return value;
		}

		Module* Mod;
		Function* CurrentFunction = nullptr;
		ScriptClosure* CurrentClosure = nullptr;
		SimpStack Stack;
		size_t PC = 0;
	};


}
