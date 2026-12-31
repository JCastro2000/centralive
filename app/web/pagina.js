"use strict";
// Todo lo que escriben otros se pone con textContent: nunca como HTML.

const $ = id => document.getElementById(id);
const hacer = (tipo, clase, texto) => {
	const e = document.createElement(tipo);
	if (clase) e.className = clase;
	if (texto !== undefined) e.textContent = texto;
	return e;
};
const identificador = () => Date.now().toString(36) + Math.random().toString(36).slice(2, 10);

let estado = null;
let pintadas = "";
let himnoAbierto = null;
let relojMensaje = 0;
let fallos = 0;
let turno = 0;

function mensaje(texto, mal) {
	const m = $("mensaje");
	m.textContent = texto;
	m.className = mal ? "mal" : "";
	m.hidden = !texto;
	clearTimeout(relojMensaje);
	relojMensaje = setTimeout(() => { m.hidden = true; }, mal ? 6000 : 3000);
}

async function pedir(ruta, cuerpo) {
	const corte = new AbortController();
	const reloj = setTimeout(() => corte.abort(), 8000);
	try {
		const opciones = { signal: corte.signal, credentials: "same-origin" };
		if (cuerpo !== undefined) {
			opciones.method = "POST";
			opciones.headers = { "Content-Type": "application/json" };
			opciones.body = JSON.stringify(cuerpo);
		}
		const r = await fetch(ruta, opciones);
		let datos = {};
		try { datos = await r.json(); } catch (e) { /* Sin cuerpo. */ }
		return { estado: r.status, datos };
	} finally {
		clearTimeout(reloj);
	}
}

const esperar = ms => new Promise(listo => setTimeout(listo, ms));

// Cada toque lleva su número: si se reintenta, el PC no lo hace dos veces.
async function enviar(ruta, cuerpo) {
	for (let fallidos = 0, esperas = 0; fallidos < 3 && esperas < 20;) {
		try {
			const r = await pedir(ruta, cuerpo);
			if (r.estado === 401) { fuera(); return false; }
			// El PC ya lo tiene y todavía no ha terminado: se vuelve a preguntar.
			if (r.datos.pendiente) {
				++esperas;
				mensaje("El PC está ocupado. Esperando…");
				await esperar(1500);
				continue;
			}
			const bien = r.estado === 200 && r.datos.bien;
			if (r.datos.mensaje) mensaje(r.datos.mensaje, !bien);
			actualizar();
			return bien;
		} catch (e) {
			++fallidos;
			await esperar(800);
		}
	}
	mensaje("El PC no contestó. Mira allí si se hizo antes de repetirlo.", true);
	return false;
}

const tocando = new Set();
async function orden(nombre, datos, boton) {
	const clave = nombre + JSON.stringify(datos || {});
	// Un toque repetido mientras el primero va de camino no cuenta.
	if (tocando.has(clave)) return false;
	tocando.add(clave);
	if (boton) boton.disabled = true;
	try {
		return await enviar("/api/orden", { id: identificador(), orden: nombre, datos: datos || {} });
	} finally {
		tocando.delete(clave);
		if (boton) boton.disabled = false;
	}
}

function fuera() {
	estado = null;
	pintadas = "";
	for (const zona of [$("salidas"), $("retorno"), $("videosAlAire")]) delete zona.dataset.huella;
	$("dentro").hidden = true;
	$("entrar").hidden = false;
}

async function actualizar() {
	const mio = ++turno;
	try {
		const r = await pedir("/api/estado");
		if (mio !== turno) return;
		fallos = 0;
		$("sinConexion").hidden = true;
		if (r.estado === 401) { fuera(); return; }
		if (r.estado === 200) { estado = r.datos; pintar(); }
	} catch (e) {
		if (mio === turno && ++fallos >= 2) $("sinConexion").hidden = false;
	}
}

function pintar() {
	$("entrar").hidden = true;
	$("dentro").hidden = false;
	const operador = estado.nivel === "Operador";
	$("quien").textContent = `${estado.nombre} · ${estado.nivel}`;
	for (const e of document.querySelectorAll("nav .operador, [data-hoja=orden] .operador")) e.hidden = !operador;
	if (!operador && ["boveda", "control"].includes(elegida)) mostrar("enviar");

	const aire = [];
	for (const s of estado.salidas || []) {
		const caja = hacer("div", `puesto ${s.clase || ""}`);
		caja.append(hacer("b", "", `Al aire en ${s.nombre}`), hacer("span", "", s.negro ? "En negro" : s.puesto || "Nada"));
		aire.push(caja);
	}
	if (estado.letra) {
		const caja = hacer("div", "puesto letra");
		caja.append(hacer("b", "", `Letra · ${estado.letra.pie}`), hacer("span", "", estado.letra.texto));
		aire.push(caja);
	}
	if (estado.patente) {
		const caja = hacer("div", "puesto sala");
		caja.append(hacer("b", "", "Aviso en la sala"), hacer("span", "", estado.patente));
		aire.push(caja);
	}
	$("alAire").replaceChildren(...aire);
	for (const p of document.querySelectorAll(".destinos")) {
		if (p.classList.contains("tenue"))
			p.textContent = estado.destinosLetra ? `La letra sale en: ${estado.destinosLetra}` :
				"En el PC no hay ningún destino marcado para la letra.";
	}
	for (const b of $("partes").children) marcarParte(b);
	pintarOrden(operador);
	if (operador) pintarOperador();
}

// Los puntos y las automatizaciones se piden por su identificador, no por su sitio.
function pintarOrden(operador) {
	const culto = estado.orden;
	const puntos = (culto && culto.puntos) || [];
	$("nombreOrden").textContent = culto ? culto.nombre : "No hay orden del culto en el PC.";
	$("marcha").hidden = !estado.marcha;
	$("textoMarcha").textContent = estado.marcha || "";
	rehacer($("puntos"), [operador, puntos], () => puntos.map((p, i) => {
		const texto = `${p.puesto ? "● " : ""}${i + 1}. ${p.nombre}${p.falta ? `\n⚠ ${p.falta}` : ""}`;
		const b = hacer(operador ? "button" : "div", `punto${p.puesto ? " puesta" : ""}`, texto);
		if (operador) b.addEventListener("click", () => orden("orden.punto", { punto: p.id }, b));
		return b;
	}));
	const automatizaciones = estado.automatizaciones || [];
	rehacer($("automatizaciones"), automatizaciones, () => automatizaciones.map(a => {
		const b = hacer("button", "", `▶ ${a.nombre}`);
		b.addEventListener("click", () => orden("automatizacion.ejecutar", { automatizacion: a.id }, b));
		return b;
	}));
}

function marcarParte(boton) {
	boton.classList.toggle("puesta", !!estado && !!estado.letra && estado.letra.pie === boton.dataset.pie);
}

function destino(entrada, texto, donde) {
	const b = hacer("button", "", texto);
	b.addEventListener("click", () => orden("lanzar", { entrada: entrada.id, destino: donde }, b));
	return b;
}

function pintarOperador() {
	// La bóveda solo se rehace si cambia: las miniaturas no parpadean.
	const huella = JSON.stringify([estado.entradas, estado.camara && [estado.camara.posiciones, estado.camara.detener]]);
	const entradas = estado.entradas || [];
	if (huella !== pintadas) {
		pintadas = huella;
		$("entradas").replaceChildren(...entradas.map(e => {
			const caja = hacer("div", "entrada");
			caja.dataset.id = e.id;
			if (e.miniatura) {
				const img = hacer("img");
				img.alt = "";
				img.src = `/api/miniatura?id=${encodeURIComponent(e.id)}&v=${e.miniatura}`;
				caja.append(img);
			} else {
				caja.append(hacer("div", "sinImagen", e.tipo));
			}
			caja.append(hacer("div", "nombre", `${e.numero}. ${e.nombre}`));
			const botones = hacer("div", "destinos");
			if (e.soloAudio) {
				const b = hacer("button", "", "Sonar o parar");
				b.addEventListener("click", () => orden("lanzar", { entrada: e.id, destino: "audio" }, b));
				botones.style.gridTemplateColumns = "1fr";
				botones.append(b);
			} else {
				botones.append(destino(e, "YouTube", "youtube"), destino(e, "Sala", "sala"), destino(e, "Ambas", "ambas"));
			}
			caja.append(botones);
			return caja;
		}));
		const camara = estado.camara;
		$("camara").hidden = !camara;
		if (camara) {
			// Por su número de memoria: la lista puede cambiar entre que se pinta y se toca.
			$("posiciones").replaceChildren(...(camara.posiciones || []).map(p => {
				const b = hacer("button", "", p.nombre);
				b.dataset.memoria = p.memoria;
				b.addEventListener("click", () => orden("camara.posicion", { memoria: p.memoria }, b));
				return b;
			}));
			$("detenerCamara").hidden = !camara.detener;
		}
	}
	for (const caja of $("entradas").children) {
		const enSalidas = (estado.salidas || []).filter(s => s.entrada === caja.dataset.id && !s.negro);
		caja.classList.toggle("youtube", enSalidas.some(s => s.clase === "youtube"));
		caja.classList.toggle("sala", !enSalidas.some(s => s.clase === "youtube") && enSalidas.length > 0);
	}
	if (estado.camara) {
		$("estadoCamara").textContent = estado.camara.estado || "";
		for (const b of $("posiciones").children)
			b.classList.toggle("puesta", Number(b.dataset.memoria) === estado.camara.ultima);
		const a = $("alternarCamara");
		a.hidden = estado.camara.generalPuesta === undefined;
		a.textContent = estado.camara.generalPuesta ? "Volver a la PTZ" : "Poner la general";
		const s = $("seguimiento");
		s.hidden = estado.camara.seguimientoPausado === undefined;
		s.textContent = estado.camara.seguimientoPausado ? "Reanudar el seguimiento" : "Pausar el seguimiento";
		s.classList.toggle("activo", !!estado.camara.seguimientoPausado);
	}

	// Se rehacen solo si cambia algo: un botón que se sustituye bajo el dedo se come el toque.
	rehacer($("salidas"), estado.salidas || [], () => (estado.salidas || []).map(s => {
		const caja = hacer("div", "salida");
		caja.append(hacer("div", "", `${s.nombre}: ${s.negro ? "en negro" : s.puesto || "nada"}`));
		const negro = hacer("button", s.negro ? "activo" : "", s.negro ? "Quitar el negro" : "Negro");
		negro.addEventListener("click", () => orden("negro", { salida: s.id, poner: !s.negro }, negro));
		caja.append(negro);
		if (s.hayLogo) {
			const logo = hacer("button", s.logo ? "activo" : "", s.logo ? "Quitar el logo" : "Logo");
			logo.addEventListener("click", () => orden("logo", { salida: s.id, poner: !s.logo }, logo));
			caja.append(logo);
		}
		return caja;
	}));
	const r = estado.retorno;
	rehacer($("retorno"), r || null, () => {
		if (!r) return [];
		const caja = hacer("div", "salida");
		caja.append(hacer("div", "", `Retorno: ${!r.distinto ? "igual a la sala" : r.negro ? "en negro" : r.puesto || "nada"}`));
		const boton = (texto, nombre, datos, activo) => {
			const b = hacer("button", activo ? "activo" : "", texto);
			b.addEventListener("click", () => orden(nombre, datos, b));
			caja.append(b);
			return b;
		};
		if (r.distinto) boton("Volver a igual", "retorno.igual", {});
		else boton("Enviar el Previo", "retorno.previo", {}).disabled = !r.previo;
		boton(r.negro ? "Quitar el negro" : "Negro", "retorno.negro", { poner: !r.negro }, r.negro);
		return [caja];
	});
	const videos = estado.videos || [];
	rehacer($("videosAlAire"), videos.map(v => [v.id, v.reproduciendo, v.nombre]), () => videos.map(v => {
		const caja = hacer("div", "video");
		caja.append(hacer("div", "queda"));
		const pausa = hacer("button", "", v.reproduciendo ? "Pausar" : "Reproducir");
		pausa.addEventListener("click", () => orden("video.reproducir", { entrada: v.id, reproducir: !v.reproduciendo }, pausa));
		const inicio = hacer("button", "", "Al inicio");
		inicio.addEventListener("click", () => orden("video.inicio", { entrada: v.id }, inicio));
		caja.append(pausa, inicio);
		return caja;
	}));
	videos.forEach((v, i) => {
		$("videosAlAire").children[i].querySelector(".queda").textContent = `${v.nombre} · quedan ${v.restante}`;
	});
}

function rehacer(zona, datos, pintar) {
	const huella = JSON.stringify(datos);
	if (zona.dataset.huella === huella) return;
	zona.dataset.huella = huella;
	zona.replaceChildren(...pintar());
}

let elegida = "enviar";
function mostrar(pestana) {
	elegida = pestana;
	for (const s of document.querySelectorAll("section[data-hoja]")) s.hidden = s.dataset.hoja !== pestana;
	for (const b of document.querySelectorAll("nav button")) b.classList.toggle("elegida", b.dataset.pestana === pestana);
}

async function consultar(ruta) {
	try {
		const r = await pedir(ruta);
		if (r.estado === 401) { fuera(); return null; }
		if (r.datos.mensaje) mensaje(r.datos.mensaje, true);
		return r.estado === 200 ? r.datos : null;
	} catch (e) {
		mensaje("Sin conexión con el PC.", true);
		return null;
	}
}

async function abrirHimno(numero) {
	const h = await consultar(`/api/himno?q=${numero}`);
	if (!h || !h.partes) return;
	himnoAbierto = numero;
	$("himnos").replaceChildren();
	$("tituloHimno").textContent = `${numero}. ${h.titulo}`;
	$("partes").replaceChildren(...h.partes.map((p, i) => {
		const b = hacer("button", "", `${p.nombre}\n${p.texto}`);
		b.dataset.pie = `Himno ${numero} · ${i + 1} de ${h.partes.length}`;
		b.addEventListener("click", () => orden("himno.poner", { numero: himnoAbierto, parte: i }, b));
		marcarParte(b);
		return b;
	}));
}

$("buscarHimno").addEventListener("submit", async e => {
	e.preventDefault();
	const r = await consultar(`/api/himnos?q=${encodeURIComponent($("textoHimno").value)}`);
	if (!r) return;
	$("tituloHimno").textContent = "";
	$("partes").replaceChildren();
	$("himnos").replaceChildren(...(r.himnos || []).map(h => {
		const b = hacer("button", "", `${h.numero}. ${h.titulo}`);
		b.addEventListener("click", () => abrirHimno(h.numero));
		return b;
	}));
	if (r.himnos && r.himnos.length === 1) abrirHimno(r.himnos[0].numero);
});

$("buscarBiblia").addEventListener("submit", async e => {
	e.preventDefault();
	const r = await consultar(`/api/biblia?q=${encodeURIComponent($("textoBiblia").value)}`);
	if (!r) return;
	$("versiculos").replaceChildren(...(r.versiculos || []).map(v => {
		const b = hacer("button", "", `${v.cita}\n${v.texto}`);
		b.addEventListener("click", () => orden("biblia.poner",
			{ libro: v.libro, capitulo: v.capitulo, versiculo: v.versiculo, hasta: v.hasta }, b));
		return b;
	}));
});

for (const b of document.querySelectorAll(".quitarLetra")) b.addEventListener("click", () => orden("letra.quitar", {}, b));

$("formPatente").addEventListener("submit", async e => {
	e.preventDefault();
	if (await orden("patente.mostrar", { patente: $("patente").value.toUpperCase() })) $("patente").value = "";
});
$("quitarPatente").addEventListener("click", () => orden("patente.quitar", {}, $("quitarPatente")));
$("alternarCamara").addEventListener("click", () => orden("camara.alternar", {}, $("alternarCamara")));
$("detenerCamara").addEventListener("click", () => orden("camara.detener", {}, $("detenerCamara")));
$("seguimiento").addEventListener("click", () =>
	orden("seguimiento.pausar", { pausar: !estado.camara.seguimientoPausado }, $("seguimiento")));

$("ordenAnterior").addEventListener("click", () => orden("orden.anterior", {}, $("ordenAnterior")));
$("ordenSiguiente").addEventListener("click", () => orden("orden.siguiente", {}, $("ordenSiguiente")));
$("detenerAutomatizacion").addEventListener("click", () =>
	orden("automatizacion.detener", {}, $("detenerAutomatizacion")));

$("enlace").addEventListener("submit", async e => {
	e.preventDefault();
	const url = $("url").value.trim();
	if (tocando.has(url)) return;
	tocando.add(url);
	if (await enviar("/api/enlace", { id: identificador(), url })) $("url").value = "";
	tocando.delete(url);
});

// Un archivo, con su porcentaje. Se reintenta con el mismo número.
function subir(archivo, tipo, id, linea, barra) {
	return new Promise(listo => {
		const x = new XMLHttpRequest();
		x.open("POST", `/api/subir?tipo=${tipo}`);
		x.setRequestHeader("Content-Type", "application/octet-stream");
		x.setRequestHeader("X-Id", id);
		x.setRequestHeader("X-Nombre", encodeURIComponent(archivo.name.slice(0, 80)));
		x.upload.onprogress = e => { if (e.lengthComputable) barra.value = e.loaded / e.total; };
		x.onload = () => {
			let r = {};
			try { r = JSON.parse(x.responseText); } catch (e) { /* Sin cuerpo. */ }
			if (x.status === 401) fuera();
			linea.textContent = `${archivo.name}: ${r.mensaje || "no se pudo enviar"}`;
			listo(!r.pendiente);
		};
		x.onerror = x.onabort = () => listo(false);
		x.send(archivo);
	});
}

async function enviarArchivos(entrada, tipo) {
	const archivos = [...entrada.files];
	entrada.value = "";
	for (const archivo of archivos) {
		const caja = hacer("div", "envio");
		const linea = hacer("div", "", `${archivo.name}: enviando…`);
		const barra = hacer("progress");
		barra.max = 1;
		barra.value = 0;
		caja.append(linea, barra);
		$("envios").prepend(caja);
		const id = identificador();
		let llego = false;
		for (let intento = 0; intento < 4 && !llego; ++intento) {
			if (intento) await esperar(2000);
			llego = await subir(archivo, tipo, id, linea, barra);
		}
		if (!llego) linea.textContent = `${archivo.name}: no llegó. Revisa la conexión y el tamaño.`;
		barra.remove();
	}
}
$("fotos").addEventListener("change", () => enviarArchivos($("fotos"), "foto"));
$("videos").addEventListener("change", () => enviarArchivos($("videos"), "video"));

$("entrar").addEventListener("submit", async e => {
	e.preventDefault();
	$("errorEntrar").textContent = "";
	try {
		const r = await pedir("/api/entrar", { clave: $("clave").value, nombre: $("nombre").value });
		if (r.estado !== 200) { $("errorEntrar").textContent = r.datos.mensaje || "No se pudo entrar."; return; }
		$("clave").value = "";
		actualizar();
	} catch (error) {
		$("errorEntrar").textContent = "Sin conexión con el PC.";
	}
});
$("salir").addEventListener("click", async () => {
	try { await pedir("/api/salir", {}); } catch (e) { /* Se sale igual. */ }
	fuera();
});
for (const b of document.querySelectorAll("nav button")) b.addEventListener("click", () => mostrar(b.dataset.pestana));

mostrar("enviar");
fuera();
actualizar();
setInterval(() => { if (!document.hidden && !$("dentro").hidden) actualizar(); }, 1500);
document.addEventListener("visibilitychange", () => { if (!document.hidden && !$("dentro").hidden) actualizar(); });
