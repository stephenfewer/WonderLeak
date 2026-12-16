#include "../Common/pch.h"
#include "disassemble.h"

/*
uint64_t udis86_get_imm(const ud_t& _ud, const ud_operand_t& _op)
{
	uint64_t v;

	if (_op._oprcode == OP_sI && _op.size != _ud.opr_mode)
	{
		if (_op.size == 8) {
			v = (int64_t)_op.lval.sbyte;
		}
		else {
			v = (int64_t)_op.lval.sdword;
		}

		if (_ud.opr_mode < 64) {
			v = v & ((1ull << _ud.opr_mode) - 1ull);
		}
	}
	else
	{
		switch (_op.size)
		{
		case 8:
			v = _op.lval.ubyte;
			break;
		case 16:
			v = _op.lval.uword;
			break;
		case 32:
			v = _op.lval.udword;
			break;
		case 64:
			v = _op.lval.uqword;
			break;
		default:
			v = 0;
			break;
		}
	}

	return v;
}
*/

uint64_t udis86_get_jimm(const ud_t& _ud, const ud_operand_t& _op)
{
	uint64_t trunc_mask = 0xffffffffffffffffull;

	if (_ud.dis_mode < 32) {
		trunc_mask >>= (64 - _ud.opr_mode);
	}

	uint64_t v;

	switch (_op.size)
	{
	case  8:
		v = (_ud.pc + _op.lval.sbyte) & trunc_mask;
		break;
	case 16:
	{
		int delta = (_op.lval.sword & trunc_mask);

		if ((_ud.pc + delta) > 0xffff) {
			v = (_ud.pc & 0xf0000) + ((_ud.pc + delta) & 0xffff);
		}
		else {
			v = _ud.pc + delta;
		}

		break;
	}
	case 32:
		v = (_ud.pc + _op.lval.sdword) & trunc_mask;
		break;
	case 64:
		v = (_ud.pc + _op.lval.sqword) & trunc_mask;
		break;
	default:
		v = 0;
		break;
	}

	return v;
}

#define MAX_X86_INSTRUCTION_LENGTH		16

void disassemble_linear_forward(void* _address, std::function<int(const ud_t& _ud)> _callback)
{
	if (_address == nullptr || _callback == nullptr) {
		RETURN_ASSERT;
	}

	ud_t ud = { 0 };

	ud.mnemonic = UD_Iinvalid;

	ud.pc = (uint64_t)_address;

#ifdef _WIN64
	ud.dis_mode = 64;
#else
	ud.dis_mode = 32;
#endif

	ud.vendor = UD_VENDOR_ANY;

	while (true)
	{
		ud_set_input_buffer(&ud, (const uint8_t*)ud.pc, MAX_X86_INSTRUCTION_LENGTH);

		if (ud_input_end(&ud)) {
			break;
		}

		if (ud_decode(&ud) == 0) {
			break;
		}

		auto length = ud_insn_len(&ud);
		if (length == 0) {
			break;
		}

		if (ud.mnemonic == UD_Iinvalid) {
			break;
		}

		if (_callback(ud) != DISASSEMBLE_CALLBACK_CONTINUE) {
			break;
		}
	}
}

void disassemble_flow_forward(void* _address, std::function<int(const ud_t& _ud)> _callback)
{
	if (_address == nullptr || _callback == nullptr) {
		RETURN_ASSERT;
	}

	std::list<void*> work;

	work.emplace_back(_address);

	std::unordered_set<void*> visited;

	while (!work.empty())
	{
		auto next_address = work.front();

		work.pop_front();

		if (visited.find(next_address) != visited.end()) {
			continue;
		}

		disassemble_linear_forward(
			next_address,
			[&work, &visited, &_callback](const ud_t& _ud)->int
			{
				visited.insert((void*)_ud.pc);

				auto res = _callback(_ud);

				if (res != DISASSEMBLE_CALLBACK_CONTINUE) 
				{
					if (res == DISASSEMBLE_CALLBACK_STOP_AND_FINISH) {
						work.clear();
					}

					return res;
				}

				switch (_ud.mnemonic)
				{
				case UD_Iint: // interrupts...
				case UD_Iint1:
				case UD_Iint3:
				case UD_Iud2:
				case UD_Ihlt:
				case UD_Iret: // returns...
				case UD_Iretf:
				case UD_Isysret:
				case UD_Isysexit:
				case UD_Iiret:
				case UD_Iiretd:
				case UD_Iiretq:
					return DISASSEMBLE_CALLBACK_STOP;
				case UD_Ijmp: // unconditional jump					
				case UD_Ijo: // conditional jumps...
				case UD_Ijno:
				case UD_Ijb:
				case UD_Ijae:
				case UD_Ijz:
				case UD_Ijnz:
				case UD_Ijbe:
				case UD_Ija:
				case UD_Ijs:
				case UD_Ijns:
				case UD_Ijp:
				case UD_Ijnp:
				case UD_Ijl:
				case UD_Ijge:
				case UD_Ijle:
				case UD_Ijg:
				case UD_Ijcxz:
				case UD_Ijecxz:
				case UD_Ijrcxz:
				{
					if (_ud.operand[0].type == UD_OP_JIMM)
					{
						work.emplace_back((void*)udis86_get_jimm(_ud, _ud.operand[0]));

						return DISASSEMBLE_CALLBACK_CONTINUE;
					}

					return DISASSEMBLE_CALLBACK_STOP;
				}
				default:
					break;
				}

				return DISASSEMBLE_CALLBACK_CONTINUE;
			}
		);
	}
}
