#include "../Common/pch.h"

#include "ModuleInfo.h"
#include "../Common/PEImage.h"
#include "../Common/Util.h"

static const char* ModuleModeNames[ModuleMode::mmMAX] = {
	"Unknown",
	"32-Bit Native",
	"64-Bit Native",
	"32-Bit Managed .NET", 
	"64-Bit Managed .NET", 
	"32-Bit Managed .NET and Native", 
	"64-Bit Managed .NET and Native", 
};

ModuleInfo::ModuleInfo(void)
{
	this->base = 0;
	this->size = 0;
	this->bits = 0;
	this->symbols = nullptr;
	this->external = false;
	this->mode = ModuleMode::mmUnknown;
}

ModuleInfo::ModuleInfo(uint64_t _base, const std::string& _mod_path)
{
	this->base = _base;
	this->size = 0;
	this->bits = 0;
	this->path = _mod_path;
	this->symbols = nullptr;
	this->external = false;
	this->mode = ModuleMode::mmUnknown;

	size_t pos = this->path.find_last_of('\\');
	if (pos == std::string::npos) {
		this->name = this->path;
	}
	else {
		this->name = this->path.substr(pos + 1);
	}
}

bool ModuleInfo::operator==(const ModuleInfo& _other) const
{
	if (this->base != _other.base) { return false; }

	if (this->size != _other.size) { return false; }

	if (this->bits != _other.bits) { return false; }

	if (this->path != _other.path) { return false; }

	if (this->name != _other.name) { return false; }

	if (this->mode != _other.mode) { return false; }

	if (!Util::isEqualSharedPtr(this->symbols, _other.symbols)) { return false; }

	if (this->external != _other.external) { return false; }

	return true;
}

bool ModuleInfo::operator!=(const ModuleInfo& _other) const
{
	return !this->operator==(_other);
}

const char* ModuleInfo::getModuleModeName(void)
{
	return ModuleModeNames[this->mode];
}

bool ModuleInfo::build(void)
{
	auto success = Util::fileMappedRead(
		this->path,
		[this](size_t _sz, uint8_t* _base_ptr, uint64_t _writetime)->bool
		{
			PEImage::View image;
			if (!image.initialize(_base_ptr, _sz)) {
				return false;
			}

			this->bits = image.bits();
			this->mode = this->bits == 64 ?
				ModuleMode::mmNative64 :
				ModuleMode::mmNative32;
			this->size = image.imageSize();

			IMAGE_DATA_DIRECTORY cor_directory = { 0 };
			if (image.dataDirectory(
					IMAGE_DIRECTORY_ENTRY_COM_DESCRIPTOR,
					cor_directory
				) &&
				(cor_directory.VirtualAddress != 0 ||
					cor_directory.Size != 0))
			{
				if (cor_directory.VirtualAddress == 0 ||
					cor_directory.Size < sizeof(IMAGE_COR20_HEADER)) {
					return false;
				}
				size_t cor_offset = 0;
				IMAGE_COR20_HEADER cor_header = { 0 };
				if (!image.rvaToFileOffset(
						cor_directory.VirtualAddress,
						cor_directory.Size,
						cor_offset
					) ||
					!image.read(cor_offset, cor_header) ||
					cor_header.cb < sizeof(cor_header) ||
					cor_header.cb > cor_directory.Size) {
					return false;
				}

				if (cor_header.MajorRuntimeVersion == COR_VERSION_MAJOR_V2)
				{
#ifdef _WIN64
					if (image.fileHeader().Machine ==
							IMAGE_FILE_MACHINE_I386 &&
						(cor_header.Flags & COMIMAGE_FLAGS_32BITREQUIRED) !=
							COMIMAGE_FLAGS_32BITREQUIRED) {
						this->bits = 64;
					}
#endif
					if ((cor_header.Flags & COMIMAGE_FLAGS_ILONLY) ==
						COMIMAGE_FLAGS_ILONLY)
					{
						this->mode = this->bits == 64 ?
							ModuleMode::mmManaged64 :
							ModuleMode::mmManaged32;
					}
					else
					{
						this->mode = this->bits == 64 ?
							ModuleMode::mmMixed64 :
							ModuleMode::mmMixed32;
					}
				}
			}

			// 32-Bit Native // no COR
			// 64-Bit Native // no COR
			// 32-Bit Managed .NET // COMIMAGE_FLAGS_ILONLY
			// 64-Bit Managed .NET // COMIMAGE_FLAGS_ILONLY
			// 32-Bit Managed .NET and Native // ~COMIMAGE_FLAGS_ILONLY
			// 64-Bit Managed .NET and Native // ~COMIMAGE_FLAGS_ILONLY

			DEBUGBREAK_ASSERT((this->bits == 64) || (this->bits == 32));
			DEBUGBREAK_ASSERT(this->size != 0);

			return true;
		}
	);

	return success;
}
