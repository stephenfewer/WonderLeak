#pragma once

#include "../../lib/udis86/decode.h"
#include "../../lib/udis86/extern.h"

#define DISASSEMBLE_CALLBACK_STOP				0
#define DISASSEMBLE_CALLBACK_STOP_AND_FINISH	1
#define DISASSEMBLE_CALLBACK_CONTINUE			2

//#define SIGN_EXTEND( V, B )  		( (V) ^ ( 1U << ( (B) - 1 ) ) ) - ( 1U << ( (B) - 1 ) )
#define SIGN_EXTEND64( V, B )  		( (V) ^ ( 1I64 << ( (B) - 1 ) ) ) - ( 1I64 << ( (B) - 1 ) )

void disassemble_linear_forward(void* _address, std::function<int(const ud_t& _ud)> _callback);

void disassemble_flow_forward(void* _address, std::function<int(const ud_t& _ud)> _callback);