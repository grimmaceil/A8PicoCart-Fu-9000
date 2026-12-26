// The 6502: ASAP's Cpu6502 (cpu6502.fu, Piotr Fusik, GPL 2 or later) as its generated C has it (asap.c, commit 466f966), every opcode, the
// undocumented ones and decimal mode with them; the memory, the events and the traps are the machine's (mos.c): PEEK, POKE, PEEKRMW,
// FETCH, CHECK_IRQ, EVENT, TRAP (a JAM opcode), RAM (page 0 and the stack), next (the next event's cycle)
static int c_Pull(void)
{
	int s = (cpu.s + 1) & 0xff;
	cpu.s = s;
	return RAM[0x100 + s];
}

static void c_PullFlags(void)
{
	int data = c_Pull();
	cpu.nz = ((data & 0x80) << 1) + (~data & 0x2);
	cpu.c = data & 1;
	cpu.vdi = data & 76;
}

static void c_Push(int data)
{
	int s = cpu.s;
	RAM[0x100 + s] = (uint8_t) data;
	cpu.s = (s - 1) & 0xff;
}

static void c_PushPc(void)
{
	c_Push(cpu.pc >> 8);
	c_Push(cpu.pc & 0xff);
}

static void c_PushFlags(int b)
{
	int nz = cpu.nz;
	b += ((nz | nz >> 1) & 0x80) + cpu.vdi + cpu.c;
	if ((nz & 0xff) == 0)
		b += 0x2;
	c_Push(b);
}

static void c_AddWithCarry(int data)
{
	int a = cpu.a;
	int vdi = cpu.vdi;
	int tmp = a + data + cpu.c;
	cpu.nz = tmp & 0xff;
	if ((vdi & 0x8) == 0) {
		cpu.vdi = (vdi & 12) + ((~(data ^ a) & (a ^ tmp)) >> 1 & 0x40);
		cpu.c = tmp >> 8;
		cpu.a = cpu.nz;
	}
	else {
		int al = (a & 0xf) + (data & 0xf) + cpu.c;
		if (al >= 10) {
			tmp += al < 26 ? 6 : -10;
			if (cpu.nz != 0)
				cpu.nz = (tmp & 0x80) + 1;
		}
		cpu.vdi = (vdi & 12) + ((~(data ^ a) & (a ^ tmp)) >> 1 & 0x40);
		if (tmp >= 0xa0) {
			cpu.c = 1;
			cpu.a = (tmp - 0xa0) & 0xff;
		}
		else {
			cpu.c = 0;
			cpu.a = tmp;
		}
	}
}

static void c_SubtractWithCarry(int data)
{
	int a = cpu.a;
	int vdi = cpu.vdi;
	int borrow = cpu.c - 1;
	int tmp = a - data + borrow;
	int al = (a & 0xf) - (data & 0xf) + borrow;
	cpu.vdi = (vdi & 12) + (((data ^ a) & (a ^ tmp)) >> 1 & 0x40);
	cpu.c = tmp >= 0 ? 1 : 0;
	cpu.nz = cpu.a = tmp & 0xff;
	if ((vdi & 0x8) != 0) {
		if (al < 0)
			cpu.a += al < -10 ? 10 : -6;
		if (cpu.c == 0)
			cpu.a = (cpu.a - 0x60) & 0xff;
	}
}

static int c_ArithmeticShiftLeft(int addr)
{
	int data = PEEKRMW(addr);
	cpu.c = data >> 7;
	data = data << 1 & 0xff;
	POKE(addr, data);
	return data;
}

static int c_RotateLeft(int addr)
{
	int data = (PEEKRMW(addr) << 1) + cpu.c;
	cpu.c = data >> 8;
	data &= 0xff;
	POKE(addr, data);
	return data;
}

static int c_LogicalShiftRight(int addr)
{
	int data = PEEKRMW(addr);
	cpu.c = data & 1;
	data >>= 1;
	POKE(addr, data);
	return data;
}

static int c_RotateRight(int addr)
{
	int data = (cpu.c << 8) + PEEKRMW(addr);
	cpu.c = data & 1;
	data >>= 1;
	POKE(addr, data);
	return data;
}

static int c_Decrement(int addr)
{
	int data = (PEEKRMW(addr) - 1) & 0xff;
	POKE(addr, data);
	return data;
}

static int c_Increment(int addr)
{
	int data = (PEEKRMW(addr) + 1) & 0xff;
	POKE(addr, data);
	return data;
}

static void c_ExecuteIrq(int b)
{
	c_PushPc();
	c_PushFlags(b);
	cpu.vdi |= 0x4;
	cpu.pc = PEEK(0xfffe) + (PEEK(0xffff) << 8);
}

static void c_Shx(int addr, int data)
{
	addr += FETCH();
	int hi = FETCH();
	data &= hi + 1;
	if (addr >= 0x100)
		hi = data - 1;
	addr += hi << 8;
	POKE(addr, data);
}

static void c_DoFrame(int cycleLimit)
{
	while (cpu.cycle < cycleLimit) {
		if (cpu.cycle >= cpu.next)
			EVENT();
		int data = FETCH();
		static const uint8_t OPCODE_CYCLES[256] = { 7, 6, 2, 8, 3, 3, 5, 5, 3, 2, 2, 2, 4, 4, 6, 6,
			2, 5, 2, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7,
			6, 6, 2, 8, 3, 3, 5, 5, 4, 2, 2, 2, 4, 4, 6, 6,
			2, 5, 2, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7,
			6, 6, 2, 8, 3, 3, 5, 5, 3, 2, 2, 2, 3, 4, 6, 6,
			2, 5, 2, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7,
			6, 6, 2, 8, 3, 3, 5, 5, 4, 2, 2, 2, 5, 4, 6, 6,
			2, 5, 2, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7,
			2, 6, 2, 6, 3, 3, 3, 3, 2, 2, 2, 2, 4, 4, 4, 4,
			2, 6, 2, 6, 4, 4, 4, 4, 2, 5, 2, 5, 5, 5, 5, 5,
			2, 6, 2, 6, 3, 3, 3, 3, 2, 2, 2, 2, 4, 4, 4, 4,
			2, 5, 2, 5, 4, 4, 4, 4, 2, 4, 2, 4, 4, 4, 4, 4,
			2, 6, 2, 8, 3, 3, 5, 5, 2, 2, 2, 2, 4, 4, 6, 6,
			2, 5, 2, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7,
			2, 6, 2, 8, 3, 3, 5, 5, 2, 2, 2, 2, 4, 4, 6, 6,
			2, 5, 2, 8, 4, 4, 6, 6, 2, 4, 2, 7, 4, 4, 7, 7 };
		cpu.cycle += OPCODE_CYCLES[data];
		int addr = 0;
		switch (data) {
		case 0x0:
			cpu.pc++;
			c_ExecuteIrq(0x30);
			continue;
		case 0x1:
		case 0x3:
		case 0x21:
		case 0x23:
		case 0x41:
		case 0x43:
		case 0x61:
		case 0x63:
		case 0x81:
		case 0x83:
		case 0xa1:
		case 0xa3:
		case 0xc1:
		case 0xc3:
		case 0xe1:
		case 0xe3:
			addr = (FETCH() + cpu.x) & 0xff;
			addr = RAM[addr] + (RAM[(addr + 1) & 0xff] << 8);
			break;
		case 0x2:
		case 0x12:
		case 0x22:
		case 0x32:
		case 0x42:
		case 0x52:
		case 0x62:
		case 0x72:
		case 0x92:
		case 0xb2:
		case 0xd2:
		case 0xf2:
			TRAP();
			continue;
		case 0x4:
		case 0x44:
		case 0x64:
		case 0x14:
		case 0x34:
		case 0x54:
		case 0x74:
		case 0xd4:
		case 0xf4:
		case 0x80:
		case 0x82:
		case 0x89:
		case 0xc2:
		case 0xe2:
			cpu.pc++;
			continue;
		case 0x5:
		case 0x6:
		case 0x7:
		case 0x24:
		case 0x25:
		case 0x26:
		case 0x27:
		case 0x45:
		case 0x46:
		case 0x47:
		case 0x65:
		case 0x66:
		case 0x67:
		case 0x84:
		case 0x85:
		case 0x86:
		case 0x87:
		case 0xa4:
		case 0xa5:
		case 0xa6:
		case 0xa7:
		case 0xc4:
		case 0xc5:
		case 0xc6:
		case 0xc7:
		case 0xe4:
		case 0xe5:
		case 0xe6:
		case 0xe7:
			addr = FETCH();
			break;
		case 0x8:
			c_PushFlags(0x30);
			continue;
		case 0x9:
		case 0x29:
		case 0x49:
		case 0x69:
		case 0xa0:
		case 0xa2:
		case 0xa9:
		case 0xc0:
		case 0xc9:
		case 0xe0:
		case 0xe9:
		case 0xeb:
			addr = cpu.pc++;
			break;
		case 0xa:
			cpu.c = cpu.a >> 7;
			cpu.nz = cpu.a = cpu.a << 1 & 0xff;
			continue;
		case 0xb:
		case 0x2b:
			cpu.nz = cpu.a &= FETCH();
			cpu.c = cpu.nz >> 7;
			continue;
		case 0xc:
			cpu.pc += 2;
			continue;
		case 0xd:
		case 0xe:
		case 0xf:
		case 0x2c:
		case 0x2d:
		case 0x2e:
		case 0x2f:
		case 0x4d:
		case 0x4e:
		case 0x4f:
		case 0x6c:
		case 0x6d:
		case 0x6e:
		case 0x6f:
		case 0x8c:
		case 0x8d:
		case 0x8e:
		case 0x8f:
		case 0xac:
		case 0xad:
		case 0xae:
		case 0xaf:
		case 0xcc:
		case 0xcd:
		case 0xce:
		case 0xcf:
		case 0xec:
		case 0xed:
		case 0xee:
		case 0xef:
			addr = FETCH();
			addr += FETCH() << 8;
			break;
		case 0x10:
			if (cpu.nz < 0x80)
				break;
			cpu.pc++;
			continue;
		case 0x11:
		case 0x31:
		case 0x51:
		case 0x71:
		case 0xb1:
		case 0xb3:
		case 0xd1:
		case 0xf1:
			;
			int zp = FETCH();
			addr = RAM[zp] + cpu.y;
			if (addr >= 0x100)
				cpu.cycle++;
			addr = (addr + (RAM[(zp + 1) & 0xff] << 8)) & 0xffff;
			break;
		case 0x13:
		case 0x33:
		case 0x53:
		case 0x73:
		case 0x91:
		case 0xd3:
		case 0xf3:
			addr = FETCH();
			addr = (RAM[addr] + (RAM[(addr + 1) & 0xff] << 8) + cpu.y) & 0xffff;
			break;
		case 0x15:
		case 0x16:
		case 0x17:
		case 0x35:
		case 0x36:
		case 0x37:
		case 0x55:
		case 0x56:
		case 0x57:
		case 0x75:
		case 0x76:
		case 0x77:
		case 0x94:
		case 0x95:
		case 0xb4:
		case 0xb5:
		case 0xd5:
		case 0xd6:
		case 0xd7:
		case 0xf5:
		case 0xf6:
		case 0xf7:
			addr = (FETCH() + cpu.x) & 0xff;
			break;
		case 0x18:
			cpu.c = 0;
			continue;
		case 0x19:
		case 0x39:
		case 0x59:
		case 0x79:
		case 0xb9:
		case 0xbb:
		case 0xbe:
		case 0xbf:
		case 0xd9:
		case 0xf9:
			addr = FETCH() + cpu.y;
			if (addr >= 0x100)
				cpu.cycle++;
			addr = (addr + (FETCH() << 8)) & 0xffff;
			break;
		case 0x1b:
		case 0x3b:
		case 0x5b:
		case 0x7b:
		case 0x99:
		case 0xdb:
		case 0xfb:
			addr = FETCH() + cpu.y;
			addr = (addr + (FETCH() << 8)) & 0xffff;
			break;
		case 0x1c:
		case 0x3c:
		case 0x5c:
		case 0x7c:
		case 0xdc:
		case 0xfc:
			if (PEEK(cpu.pc) + cpu.x >= 0x100)
				cpu.cycle++;
			cpu.pc += 2;
			continue;
		case 0x1d:
		case 0x3d:
		case 0x5d:
		case 0x7d:
		case 0xbc:
		case 0xbd:
		case 0xdd:
		case 0xfd:
			addr = FETCH() + cpu.x;
			if (addr >= 0x100)
				cpu.cycle++;
			addr = (addr + (FETCH() << 8)) & 0xffff;
			break;
		case 0x1e:
		case 0x1f:
		case 0x3e:
		case 0x3f:
		case 0x5e:
		case 0x5f:
		case 0x7e:
		case 0x7f:
		case 0x9d:
		case 0xde:
		case 0xdf:
		case 0xfe:
		case 0xff:
			addr = FETCH() + cpu.x;
			addr = (addr + (FETCH() << 8)) & 0xffff;
			break;
		case 0x20:
			addr = FETCH();
			c_PushPc();
			cpu.pc = addr + (PEEK(cpu.pc) << 8);
			continue;
		case 0x28:
			c_PullFlags();
			CHECK_IRQ();
			continue;
		case 0x2a:
			cpu.a = (cpu.a << 1) + cpu.c;
			cpu.c = cpu.a >> 8;
			cpu.nz = cpu.a &= 0xff;
			continue;
		case 0x30:
			if (cpu.nz >= 0x80)
				break;
			cpu.pc++;
			continue;
		case 0x38:
			cpu.c = 1;
			continue;
		case 0x40:
			c_PullFlags();
			cpu.pc = c_Pull();
			cpu.pc += c_Pull() << 8;
			CHECK_IRQ();
			continue;
		case 0x48:
			c_Push(cpu.a);
			continue;
		case 0x4a:
			cpu.c = cpu.a & 1;
			cpu.nz = cpu.a >>= 1;
			continue;
		case 0x4b:
			cpu.a &= FETCH();
			cpu.c = cpu.a & 1;
			cpu.nz = cpu.a >>= 1;
			continue;
		case 0x4c:
			addr = FETCH();
			addr += PEEK(cpu.pc) << 8;
			if (addr == cpu.pc - 2 && cpu.cycle < cpu.next)	// JMP *: straight to the next event
				cpu.cycle = cpu.next;
			cpu.pc = addr;
			continue;
		case 0x50:
			if ((cpu.vdi & 0x40) == 0)
				break;
			cpu.pc++;
			continue;
		case 0x58:
			cpu.vdi &= 72;
			CHECK_IRQ();
			continue;
		case 0x60:
			cpu.pc = c_Pull();
			cpu.pc = (cpu.pc + (c_Pull() << 8) + 1) & 0xffff;
			continue;
		case 0x68:
			cpu.nz = cpu.a = c_Pull();
			continue;
		case 0x6a:
			cpu.nz = (cpu.c << 7) + (cpu.a >> 1);
			cpu.c = cpu.a & 1;
			cpu.a = cpu.nz;
			continue;
		case 0x6b:
			data = cpu.a & FETCH();
			cpu.nz = cpu.a = (data >> 1) + (cpu.c << 7);
			cpu.vdi = (cpu.vdi & 12) + ((cpu.a ^ data) & 0x40);
			if ((cpu.vdi & 0x8) == 0)
				cpu.c = data >> 7;
			else {
				if ((data & 0xf) >= 5)
					cpu.a = (cpu.a & 0xf0) + ((cpu.a + 6) & 0xf);
				if (data >= 0x50) {
					cpu.a = (cpu.a + 0x60) & 0xff;
					cpu.c = 1;
				}
				else
					cpu.c = 0;
			}
			continue;
		case 0x70:
			if ((cpu.vdi & 0x40) != 0)
				break;
			cpu.pc++;
			continue;
		case 0x78:
			cpu.vdi |= 0x4;
			continue;
		case 0x88:
			cpu.nz = cpu.y = (cpu.y - 1) & 0xff;
			continue;
		case 0x8a:
			cpu.nz = cpu.a = cpu.x;
			continue;
		case 0x8b:
			data = FETCH();
			cpu.a &= (data | 0xef) & cpu.x;
			cpu.nz = cpu.a & data;
			continue;
		case 0x90:
			if (cpu.c == 0)
				break;
			cpu.pc++;
			continue;
		case 0x93:
			{
				addr = FETCH();
				int hi = RAM[(addr + 1) & 0xff];
				addr = RAM[addr];
				data = (hi + 1) & cpu.a & cpu.x;
				addr += cpu.y;
				if (addr >= 0x100)
					hi = data - 1;
				addr += hi << 8;
				POKE(addr, data);
			}
			continue;
		case 0x96:
		case 0x97:
		case 0xb6:
		case 0xb7:
			addr = (FETCH() + cpu.y) & 0xff;
			break;
		case 0x98:
			cpu.nz = cpu.a = cpu.y;
			continue;
		case 0x9a:
			cpu.s = cpu.x;
			continue;
		case 0x9b:
			cpu.s = cpu.a & cpu.x;
			c_Shx(cpu.y, cpu.s);
			continue;
		case 0x9c:
			c_Shx(cpu.x, cpu.y);
			continue;
		case 0x9e:
			c_Shx(cpu.y, cpu.x);
			continue;
		case 0x9f:
			c_Shx(cpu.y, cpu.a & cpu.x);
			continue;
		case 0xa8:
			cpu.nz = cpu.y = cpu.a;
			continue;
		case 0xaa:
			cpu.nz = cpu.x = cpu.a;
			continue;
		case 0xab:
			cpu.nz = cpu.x = cpu.a &= FETCH();
			continue;
		case 0xb0:
			if (cpu.c != 0)
				break;
			cpu.pc++;
			continue;
		case 0xb8:
			cpu.vdi &= 12;
			continue;
		case 0xba:
			cpu.nz = cpu.x = cpu.s;
			continue;
		case 0xc8:
			cpu.nz = cpu.y = (cpu.y + 1) & 0xff;
			continue;
		case 0xca:
			cpu.nz = cpu.x = (cpu.x - 1) & 0xff;
			continue;
		case 0xcb:
			cpu.nz = FETCH();
			cpu.x &= cpu.a;
			cpu.c = cpu.x >= cpu.nz ? 1 : 0;
			cpu.nz = cpu.x = (cpu.x - cpu.nz) & 0xff;
			continue;
		case 0xd0:
			if ((cpu.nz & 0xff) != 0)
				break;
			cpu.pc++;
			continue;
		case 0xd8:
			cpu.vdi &= 68;
			continue;
		case 0xe8:
			cpu.nz = cpu.x = (cpu.x + 1) & 0xff;
			continue;
		case 0xea:
		case 0x1a:
		case 0x3a:
		case 0x5a:
		case 0x7a:
		case 0xda:
		case 0xfa:
			continue;
		case 0xf0:
			if ((cpu.nz & 0xff) == 0)
				break;
			cpu.pc++;
			continue;
		case 0xf8:
			cpu.vdi |= 0x8;
			continue;
		default:
			__builtin_unreachable();
		}
		switch (data) {
		case 0x1:
		case 0x5:
		case 0x9:
		case 0xd:
		case 0x11:
		case 0x15:
		case 0x19:
		case 0x1d:
			cpu.nz = cpu.a |= PEEK(addr);
			break;
		case 0x3:
		case 0x7:
		case 0xf:
		case 0x13:
		case 0x17:
		case 0x1b:
		case 0x1f:
			cpu.nz = cpu.a |= c_ArithmeticShiftLeft(addr);
			break;
		case 0x6:
		case 0xe:
		case 0x16:
		case 0x1e:
			cpu.nz = c_ArithmeticShiftLeft(addr);
			break;
		case 0x10:
		case 0x30:
		case 0x50:
		case 0x70:
		case 0x90:
		case 0xb0:
		case 0xd0:
		case 0xf0:
			addr = (PEEK(cpu.pc) ^ 0x80) - 0x80;
			cpu.pc++;
			addr += cpu.pc;
			cpu.cycle += (addr ^ cpu.pc) >> 8 != 0 ? 2 : 1;
			cpu.pc = addr;
			break;
		case 0x21:
		case 0x25:
		case 0x29:
		case 0x2d:
		case 0x31:
		case 0x35:
		case 0x39:
		case 0x3d:
			cpu.nz = cpu.a &= PEEK(addr);
			break;
		case 0x23:
		case 0x27:
		case 0x2f:
		case 0x33:
		case 0x37:
		case 0x3b:
		case 0x3f:
			cpu.nz = cpu.a &= c_RotateLeft(addr);
			break;
		case 0x24:
		case 0x2c:
			cpu.nz = PEEK(addr);
			cpu.vdi = (cpu.vdi & 12) + (cpu.nz & 0x40);
			cpu.nz = ((cpu.nz & 0x80) << 1) + (cpu.nz & cpu.a);
			break;
		case 0x26:
		case 0x2e:
		case 0x36:
		case 0x3e:
			cpu.nz = c_RotateLeft(addr);
			break;
		case 0x41:
		case 0x45:
		case 0x49:
		case 0x4d:
		case 0x51:
		case 0x55:
		case 0x59:
		case 0x5d:
			cpu.nz = cpu.a ^= PEEK(addr);
			break;
		case 0x43:
		case 0x47:
		case 0x4f:
		case 0x53:
		case 0x57:
		case 0x5b:
		case 0x5f:
			cpu.nz = cpu.a ^= c_LogicalShiftRight(addr);
			break;
		case 0x46:
		case 0x4e:
		case 0x56:
		case 0x5e:
			cpu.nz = c_LogicalShiftRight(addr);
			break;
		case 0x61:
		case 0x65:
		case 0x69:
		case 0x6d:
		case 0x71:
		case 0x75:
		case 0x79:
		case 0x7d:
			c_AddWithCarry(PEEK(addr));
			break;
		case 0x63:
		case 0x67:
		case 0x6f:
		case 0x73:
		case 0x77:
		case 0x7b:
		case 0x7f:
			c_AddWithCarry(c_RotateRight(addr));
			break;
		case 0x66:
		case 0x6e:
		case 0x76:
		case 0x7e:
			cpu.nz = c_RotateRight(addr);
			break;
		case 0x6c:
			cpu.pc = PEEK(addr);
			if ((++addr & 0xff) == 0)
				addr -= 0xff;
			cpu.pc += PEEK(addr) << 8;
			break;
		case 0x81:
		case 0x85:
		case 0x8d:
		case 0x91:
		case 0x95:
		case 0x99:
		case 0x9d:
			POKE(addr, cpu.a);
			break;
		case 0x83:
		case 0x87:
		case 0x8f:
		case 0x97:
			POKE(addr, cpu.a & cpu.x);
			break;
		case 0x84:
		case 0x8c:
		case 0x94:
			POKE(addr, cpu.y);
			break;
		case 0x86:
		case 0x8e:
		case 0x96:
			POKE(addr, cpu.x);
			break;
		case 0xa0:
		case 0xa4:
		case 0xac:
		case 0xb4:
		case 0xbc:
			cpu.nz = cpu.y = PEEK(addr);
			break;
		case 0xa1:
		case 0xa5:
		case 0xa9:
		case 0xad:
		case 0xb1:
		case 0xb5:
		case 0xb9:
		case 0xbd:
			cpu.nz = cpu.a = PEEK(addr);
			break;
		case 0xa2:
		case 0xa6:
		case 0xae:
		case 0xb6:
		case 0xbe:
			cpu.nz = cpu.x = PEEK(addr);
			break;
		case 0xa3:
		case 0xa7:
		case 0xaf:
		case 0xb3:
		case 0xb7:
		case 0xbf:
			cpu.nz = cpu.x = cpu.a = PEEK(addr);
			break;
		case 0xbb:
			cpu.nz = cpu.x = cpu.a = cpu.s &= PEEK(addr);
			break;
		case 0xc0:
		case 0xc4:
		case 0xcc:
			cpu.nz = PEEK(addr);
			cpu.c = cpu.y >= cpu.nz ? 1 : 0;
			cpu.nz = (cpu.y - cpu.nz) & 0xff;
			break;
		case 0xc1:
		case 0xc5:
		case 0xc9:
		case 0xcd:
		case 0xd1:
		case 0xd5:
		case 0xd9:
		case 0xdd:
			cpu.nz = PEEK(addr);
			cpu.c = cpu.a >= cpu.nz ? 1 : 0;
			cpu.nz = (cpu.a - cpu.nz) & 0xff;
			break;
		case 0xc3:
		case 0xc7:
		case 0xcf:
		case 0xd3:
		case 0xd7:
		case 0xdb:
		case 0xdf:
			data = c_Decrement(addr);
			cpu.c = cpu.a >= data ? 1 : 0;
			cpu.nz = (cpu.a - data) & 0xff;
			break;
		case 0xc6:
		case 0xce:
		case 0xd6:
		case 0xde:
			cpu.nz = c_Decrement(addr);
			break;
		case 0xe0:
		case 0xe4:
		case 0xec:
			cpu.nz = PEEK(addr);
			cpu.c = cpu.x >= cpu.nz ? 1 : 0;
			cpu.nz = (cpu.x - cpu.nz) & 0xff;
			break;
		case 0xe1:
		case 0xe5:
		case 0xe9:
		case 0xeb:
		case 0xed:
		case 0xf1:
		case 0xf5:
		case 0xf9:
		case 0xfd:
			c_SubtractWithCarry(PEEK(addr));
			break;
		case 0xe3:
		case 0xe7:
		case 0xef:
		case 0xf3:
		case 0xf7:
		case 0xfb:
		case 0xff:
			c_SubtractWithCarry(c_Increment(addr));
			break;
		case 0xe6:
		case 0xee:
		case 0xf6:
		case 0xfe:
			cpu.nz = c_Increment(addr);
			break;
		default:
			__builtin_unreachable();
		}
	}
}

