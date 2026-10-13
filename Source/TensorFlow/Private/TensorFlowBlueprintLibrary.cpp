#include "TensorFlowBlueprintLibrary.h"
#include "TensorFlow.h"
#include "PythonImageLibrary.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"

// The image code lives in PythonCLI (UPythonImageLibrary); these keep TensorFlow's Blueprint API.

namespace TensorFlowImagePrivate
{
	static FPyImageOptions ToPy(const FTensorFlowImageOptions& Options)
	{
		FPyImageOptions Out;
		Out.Channels = Options.Channels == ETensorFlowChannels::Grayscale ? EPyImageChannels::Grayscale
			: Options.Channels == ETensorFlowChannels::RGB ? EPyImageChannels::RGB : EPyImageChannels::RGBA;
		Out.Normalization = Options.Normalization == ETensorFlowNormalization::MinusOneToOne ? EPyImageNormalization::MinusOneToOne
			: Options.Normalization == ETensorFlowNormalization::Raw ? EPyImageNormalization::Raw : EPyImageNormalization::ZeroToOne;
		Out.Size = Options.Size;
		Out.bInvert = Options.bInvert;
		Out.bChannelsFirst = Options.bChannelsFirst;
		return Out;
	}

	/** Square side for Count values, or 0. */
	static int32 SquareSide(int32 Count)
	{
		const int32 Side = FMath::RoundToInt(FMath::Sqrt((float)Count));
		return Side * Side == Count ? Side : 0;
	}
}

bool UTensorFlowBlueprintLibrary::ReadTexture(UTexture2D* Texture, TArray<FLinearColor>& OutPixels, int32& OutWidth, int32& OutHeight, FString& OutError)
{
	return UPythonImageLibrary::ReadTexture(Texture, OutPixels, OutWidth, OutHeight, OutError);
}

bool UTensorFlowBlueprintLibrary::ReadRenderTarget(UTextureRenderTarget2D* RenderTarget, TArray<FLinearColor>& OutPixels, int32& OutWidth, int32& OutHeight, FString& OutError)
{
	return UPythonImageLibrary::ReadRenderTarget(RenderTarget, OutPixels, OutWidth, OutHeight, OutError);
}

FPyTensor UTensorFlowBlueprintLibrary::PixelsToTensor(const TArray<FLinearColor>& Pixels, int32 Width, int32 Height, const FTensorFlowImageOptions& Options)
{
	return UPythonImageLibrary::PixelsToTensor(Pixels, Width, Height, TensorFlowImagePrivate::ToPy(Options));
}

FPyTensor UTensorFlowBlueprintLibrary::TextureToTensor(UTexture2D* Texture, const FTensorFlowImageOptions& Options)
{
	return UPythonImageLibrary::TextureToTensor(Texture, TensorFlowImagePrivate::ToPy(Options));
}

FPyTensor UTensorFlowBlueprintLibrary::RenderTargetToTensor(UTextureRenderTarget2D* RenderTarget, const FTensorFlowImageOptions& Options)
{
	return UPythonImageLibrary::RenderTargetToTensor(RenderTarget, TensorFlowImagePrivate::ToPy(Options));
}

UTexture2D* UTensorFlowBlueprintLibrary::TensorToTexture(const FPyTensor& Tensor, bool bChannelsFirst)
{
	return UPythonImageLibrary::TensorToTexture(Tensor, bChannelsFirst);
}

TArray<float> UTensorFlowBlueprintLibrary::Conv_GreyScaleTexture2DToFloatArray(UTexture2D* InTexture)
{
	FTensorFlowImageOptions Options;
	Options.Channels = ETensorFlowChannels::Grayscale;
	return TextureToTensor(InTexture, Options).ToFloats();
}

TArray<float> UTensorFlowBlueprintLibrary::Conv_Texture2DToFloatArray(UTexture2D* InTexture)
{
	FTensorFlowImageOptions Options;
	Options.Channels = ETensorFlowChannels::RGBA;
	return TextureToTensor(InTexture, Options).ToFloats();
}

TArray<float> UTensorFlowBlueprintLibrary::InvertFloatArray(const TArray<float>& InFloatArray)
{
	TArray<float> Out;
	Out.Reserve(InFloatArray.Num());
	for (const float V : InFloatArray)
	{
		Out.Add(1.f - V);
	}
	return Out;
}

UTexture2D* UTensorFlowBlueprintLibrary::Conv_GrayScaleFloatArrayToTexture2D(const TArray<float>& InFloatArray, const FVector2D Size)
{
	using namespace TensorFlowImagePrivate;
	int32 W = (int32)Size.X, H = (int32)Size.Y;
	if (W <= 0 || H <= 0)
	{
		W = H = SquareSide(InFloatArray.Num());
	}
	if (W <= 0 || W * H != InFloatArray.Num())
	{
		UE_LOG(LogTensorFlow, Warning, TEXT("ToTexture2D (Grayscale Array): %d values don't make a %dx%d image (give Size, or a square count)"), InFloatArray.Num(), W, H);
		return nullptr;
	}
	return UPythonImageLibrary::TensorToTexture(FPyTensor::FromFloats(InFloatArray, { H, W }));
}

UTexture2D* UTensorFlowBlueprintLibrary::Conv_FloatArrayToTexture2D(const TArray<float>& InFloatArray, const FVector2D Size)
{
	using namespace TensorFlowImagePrivate;
	int32 W = (int32)Size.X, H = (int32)Size.Y;
	if (W <= 0 || H <= 0)
	{
		W = H = InFloatArray.Num() % 4 == 0 ? SquareSide(InFloatArray.Num() / 4) : 0;
	}
	if (W <= 0 || W * H * 4 != InFloatArray.Num())
	{
		UE_LOG(LogTensorFlow, Warning, TEXT("ToTexture2D (Float Array): %d values don't make a %dx%d RGBA image (4 per pixel)"), InFloatArray.Num(), W, H);
		return nullptr;
	}
	return UPythonImageLibrary::TensorToTexture(FPyTensor::FromFloats(InFloatArray, { H, W, 4 }));
}

UTexture2D* UTensorFlowBlueprintLibrary::Conv_RenderTargetTextureToTexture2D(UTextureRenderTarget2D* InTexture)
{
	TArray<FLinearColor> Pixels;
	int32 W = 0, H = 0;
	FString Error;
	if (!UPythonImageLibrary::ReadRenderTarget(InTexture, Pixels, W, H, Error))
	{
		UE_LOG(LogTensorFlow, Warning, TEXT("ToTexture2D (Render Target 2D): %s"), *Error);
		return nullptr;
	}
	return UPythonImageLibrary::MakeTexture(Pixels, W, H);
}

TArray<float> UTensorFlowBlueprintLibrary::Conv_ByteToFloatArray(const TArray<uint8>& InByteArray, float Scale)
{
	TArray<float> Out;
	Out.Reserve(InByteArray.Num());
	for (const uint8 B : InByteArray)
	{
		Out.Add(B * Scale);
	}
	return Out;
}
