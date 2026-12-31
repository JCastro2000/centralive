// convertir_pdf <archivo.pdf> <carpeta>: deja en la carpeta «total» (cuántas láminas
// hay), una imagen por lámina y, si falla, «error». Usa lo que trae Windows.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <winrt/Windows.Data.Pdf.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>

#include <algorithm>
#include <cstdio>
#include <string>

namespace Pdf = winrt::Windows::Data::Pdf;
namespace Almacen = winrt::Windows::Storage;

namespace {

bool escribir(const std::wstring &ruta, const void *datos, size_t largo)
{
	// Con otro nombre primero: nadie lee un archivo a medias.
	const std::wstring parte = ruta + L".parte";
	FILE *f = nullptr;
	if (_wfopen_s(&f, parte.c_str(), L"wb"))
		return false;
	const bool bien = std::fwrite(datos, 1, largo, f) == largo;
	std::fclose(f);
	return bien && MoveFileExW(parte.c_str(), ruta.c_str(), MOVEFILE_REPLACE_EXISTING);
}

void convertir(const std::wstring &pdf, const std::wstring &carpeta)
{
	const auto archivo = Almacen::StorageFile::GetFileFromPathAsync(pdf).get();
	const auto documento = Pdf::PdfDocument::LoadFromFileAsync(archivo).get();
	const uint32_t total = documento.PageCount();
	const std::string cuantas = std::to_string(total);
	escribir(carpeta + L"\\total", cuantas.data(), cuantas.size());
	for (uint32_t i = 0; i < total; ++i) {
		wchar_t nombre[16];
		swprintf_s(nombre, L"\\%04u.png", i + 1);
		const std::wstring destino = carpeta + nombre;
		if (GetFileAttributesW(destino.c_str()) != INVALID_FILE_ATTRIBUTES)
			continue;
		const auto pagina = documento.GetPage(i);
		const auto medida = pagina.Size();
		const double escala = std::min(1920.0 / medida.Width, 1080.0 / medida.Height);
		Pdf::PdfPageRenderOptions opciones;
		opciones.DestinationWidth(uint32_t(medida.Width * escala + 0.5));
		opciones.DestinationHeight(uint32_t(medida.Height * escala + 0.5));
		Almacen::Streams::InMemoryRandomAccessStream flujo;
		pagina.RenderToStreamAsync(flujo, opciones).get();
		Almacen::Streams::DataReader lector(flujo.GetInputStreamAt(0));
		const uint32_t largo = uint32_t(flujo.Size());
		lector.LoadAsync(largo).get();
		std::basic_string<uint8_t> datos(largo, 0);
		lector.ReadBytes(winrt::array_view<uint8_t>(datos.data(), datos.data() + largo));
		if (!escribir(destino, datos.data(), largo))
			throw winrt::hresult_error(E_FAIL, L"no se pudo escribir en el disco");
	}
}

} // namespace

int wmain(int argc, wchar_t **argv)
{
	if (argc != 3)
		return 2;
	std::wstring carpeta = argv[2];
	std::replace(carpeta.begin(), carpeta.end(), L'/', L'\\');
	int resultado = 0;
	try {
		winrt::init_apartment();
		convertir(argv[1], carpeta);
	} catch (const winrt::hresult_error &) {
		// Lo que dice Windows aquí no ayuda a nadie.
		const std::string motivo = "no es un PDF que se pueda abrir (puede estar da\xc3\xb1" "ado o tener contrase\xc3\xb1" "a)";
		escribir(carpeta + L"\\error", motivo.data(), motivo.size());
		resultado = 1;
	}
	// Sin el cierre normal: ahí es donde falla el lector de PDF de Windows.
	TerminateProcess(GetCurrentProcess(), UINT(resultado));
}
