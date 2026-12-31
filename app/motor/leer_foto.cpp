// leer_foto idiomas <salida.json>
// leer_foto leer <imagen> <idioma> <salida.json>
// El texto de una foto con el lector que trae Windows (Windows.Media.Ocr). Va aparte del
// programa: si tarda o falla, la transmisión no se entera.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Media.Ocr.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>

#include <algorithm>
#include <cstdio>
#include <string>

namespace Json = winrt::Windows::Data::Json;
namespace Imagen = winrt::Windows::Graphics::Imaging;
namespace Ocr = winrt::Windows::Media::Ocr;
namespace Almacen = winrt::Windows::Storage;

namespace {

bool escribir(const wchar_t *ruta, const Json::JsonObject &objeto)
{
	const std::string datos = winrt::to_string(objeto.Stringify());
	FILE *f = nullptr;
	if (_wfopen_s(&f, ruta, L"wb"))
		return false;
	const bool bien = std::fwrite(datos.data(), 1, datos.size(), f) == datos.size();
	std::fclose(f);
	return bien;
}

Json::JsonObject idiomas()
{
	Json::JsonArray lista;
	for (const auto &idioma : Ocr::OcrEngine::AvailableRecognizerLanguages()) {
		Json::JsonObject uno;
		uno.Insert(L"etiqueta", Json::JsonValue::CreateStringValue(idioma.LanguageTag()));
		uno.Insert(L"nombre", Json::JsonValue::CreateStringValue(idioma.DisplayName()));
		lista.Append(uno);
	}
	Json::JsonObject todo;
	todo.Insert(L"idiomas", lista);
	return todo;
}

Json::JsonObject leer(std::wstring ruta, const wchar_t *idioma)
{
	std::replace(ruta.begin(), ruta.end(), L'/', L'\\');
	const auto motor = Ocr::OcrEngine::TryCreateFromLanguage(winrt::Windows::Globalization::Language(idioma));
	if (!motor)
		throw winrt::hresult_error(E_FAIL, L"Windows no tiene el lector para ese idioma.");
	const auto archivo = Almacen::StorageFile::GetFileFromPathAsync(ruta).get();
	const auto flujo = archivo.OpenAsync(Almacen::FileAccessMode::Read).get();
	const auto decodificador = Imagen::BitmapDecoder::CreateAsync(flujo).get();
	const auto mapa = decodificador
						  .GetSoftwareBitmapAsync(Imagen::BitmapPixelFormat::Bgra8,
												  Imagen::BitmapAlphaMode::Premultiplied)
						  .get();
	const auto resultado = motor.RecognizeAsync(mapa).get();
	Json::JsonArray lineas;
	for (const auto &linea : resultado.Lines()) {
		float x0 = 1e9f, y0 = 1e9f, x1 = 0, y1 = 0;
		for (const auto &palabra : linea.Words()) {
			const auto r = palabra.BoundingRect();
			x0 = std::min(x0, r.X);
			y0 = std::min(y0, r.Y);
			x1 = std::max(x1, r.X + r.Width);
			y1 = std::max(y1, r.Y + r.Height);
		}
		Json::JsonObject una;
		una.Insert(L"texto", Json::JsonValue::CreateStringValue(linea.Text()));
		una.Insert(L"x", Json::JsonValue::CreateNumberValue(x0));
		una.Insert(L"y", Json::JsonValue::CreateNumberValue(y0));
		una.Insert(L"ancho", Json::JsonValue::CreateNumberValue(x1 - x0));
		una.Insert(L"alto", Json::JsonValue::CreateNumberValue(y1 - y0));
		lineas.Append(una);
	}
	Json::JsonObject todo;
	todo.Insert(L"lineas", lineas);
	return todo;
}

} // namespace

int wmain(int argc, wchar_t **argv)
{
	const bool lista = argc == 3 && std::wstring(argv[1]) == L"idiomas";
	if (!lista && !(argc == 5 && std::wstring(argv[1]) == L"leer"))
		return 2;
	const wchar_t *salida = argv[argc - 1];
	try {
		winrt::init_apartment();
		if (!escribir(salida, lista ? idiomas() : leer(argv[2], argv[3])))
			return 1;
	} catch (const winrt::hresult_error &e) {
		Json::JsonObject mal;
		mal.Insert(L"error", Json::JsonValue::CreateStringValue(e.message()));
		escribir(salida, mal);
		return 1;
	}
	return 0;
}
