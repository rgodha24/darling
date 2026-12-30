// Copyright (C) 2026 Lubos Dolezel
//
// A fragment output that is only present when a function constant holds ([[color(1), function_constant(c)]]) is
// described with the wrapper `air.function_constant, <predicate>` before its kind. It is translated as the output it
// would be, at its own Location, and an unknown kind inside the wrapper is still refused.

#include "../../src/iridium/air.cpp"

#include <llvm-c/BitWriter.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

LLVMMetadataRef text(LLVMContextRef context, const char* value) {
	return LLVMMDStringInContext2(context, value, std::strlen(value));
}

LLVMMetadataRef node(LLVMContextRef context, std::vector<LLVMMetadataRef> operands) {
	return LLVMMDNodeInContext2(context, operands.data(), operands.size());
}

// The message of the failed translation, or an empty string.
std::string translate(const char* wrappedKind) {
	auto context = LLVMContextCreate();
	auto module = LLVMModuleCreateWithNameInContext("function-constant-output", context);
	auto floatType = LLVMFloatTypeInContext(context);
	auto int32 = LLVMInt32TypeInContext(context);
	auto vectorType = LLVMVectorType(floatType, 4);
	auto predicate = LLVMAddGlobal(module, LLVMInt8TypeInContext(context), "secondOutput");
	auto resultType = LLVMStructCreateNamed(context, "Result");
	LLVMTypeRef members[] = { vectorType, vectorType };
	LLVMStructSetBody(resultType, members, 2, false);
	auto function = LLVMAddFunction(module, "twoOutputs", LLVMFunctionType(resultType, nullptr, 0, false));
	auto builder = LLVMCreateBuilderInContext(context);
	LLVMPositionBuilderAtEnd(builder, LLVMAppendBasicBlockInContext(context, function, "entry"));
	LLVMBuildRet(builder, LLVMConstNull(resultType));
	auto index = [&](unsigned value) { return LLVMValueAsMetadata(LLVMConstInt(int32, value, false)); };
	auto first = node(context, { text(context, "air.render_target"), index(0), index(0),
		text(context, "air.arg_type_name"), text(context, "float4") });
	auto second = node(context, { text(context, "air.function_constant"), LLVMValueAsMetadata(predicate),
		text(context, wrappedKind), index(1), index(0), text(context, "air.arg_type_name"), text(context, "float4") });
	auto root = node(context, { LLVMValueAsMetadata(function), node(context, { first, second }), node(context, {}) });
	LLVMAddNamedMetadataOperand(module, "air.fragment", LLVMMetadataAsValue(context, root));
	auto bitcode = LLVMWriteBitcodeToMemoryBuffer(module);

	std::string message;
	try {
		Iridium::AIR::Function translated(Iridium::AIR::Function::Type::Fragment, "twoOutputs",
			LLVMGetBufferStart(bitcode), LLVMGetBufferSize(bitcode));
		Iridium::SPIRV::Builder spirv;
		spirv.setVersion(1, 5);
		spirv.requireCapability(Iridium::SPIRV::Capability::Shader);
		spirv.setAddressingModel(Iridium::SPIRV::AddressingModel::Logical);
		spirv.setMemoryModel(Iridium::SPIRV::MemoryModel::GLSL450);
		Iridium::OutputInfo info;
		translated.analyze(spirv, info);
	} catch (const std::exception& exception) {
		message = exception.what();
	}
	LLVMDisposeMemoryBuffer(bitcode);
	LLVMDisposeBuilder(builder);
	LLVMDisposeModule(module);
	LLVMContextDispose(context);
	return message;
}

}

int main() {
	if (!Iridium::DynamicLLVM::init()) return 2;
	const std::string wrapped = translate("air.render_target");
	const std::string unknown = translate("air.future_stage_output");
	const bool accepted = wrapped.empty();
	const bool refused = unknown.find("air.future_stage_output") != std::string::npos;
	std::printf("%s an output with a function constant: %s\n", accepted ? "PASS" : "FAIL",
		accepted ? "translated" : wrapped.c_str());
	std::printf("%s an unknown kind with a function constant: %s\n", refused ? "PASS" : "FAIL",
		unknown.empty() ? "translated" : unknown.c_str());
	return accepted && refused ? 0 : 1;
}
