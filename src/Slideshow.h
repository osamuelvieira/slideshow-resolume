#pragma once
#include <FFGLSDK.h>
#include <string>
#include "ImageLoader.h"

// FFGL source plugin that shows images inside a single Resolume clip.
// v0.1 (proof of concept): shows the image chosen in the "Imagens" parameter, fitted to the output.
class Slideshow : public CFFGLPlugin
{
public:
	Slideshow();
	~Slideshow() override;

	FFResult InitGL( const FFGLViewportStruct* vp ) override;
	FFResult ProcessOpenGL( ProcessOpenGLStruct* pGL ) override;
	FFResult DeInitGL() override;

	FFResult SetFloatParameter( unsigned int index, float value ) override;
	float GetFloatParameter( unsigned int index ) override;
	FFResult SetTextParameter( unsigned int index, const char* value ) override;
	char* GetTextParameter( unsigned int index ) override;

private:
	void UploadTexture( const DecodedImage& image );
	void ReleaseTexture();

	ImageLoader loader;
	std::string imagePath;

	ffglex::FFGLShader shader;
	ffglex::FFGLScreenQuad quad;
	GLuint texture  = 0;
	int imageWidth  = 0;
	int imageHeight = 0;
};
