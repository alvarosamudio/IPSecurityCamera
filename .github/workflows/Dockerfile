ARG BASE_IMAGE=linuxdeepin/deepin:latest
FROM ${BASE_IMAGE} AS builder

ENV DEBIAN_FRONTEND=noninteractive

WORKDIR /build

# Primero sólo debian/: así las dependencias salen de debian/control y no hay
# que repetirlas en el flujo de trabajo, que es como acaban desincronizándose.
COPY debian/ /build/debian/
RUN apt-get update && \
    apt-get install -y --no-install-recommends build-essential dpkg-dev fakeroot && \
    apt-get build-dep -y --no-install-recommends ./ && \
    rm -rf /var/lib/apt/lists/*

COPY . /build

# Las pruebas unitarias corren aquí dentro: debian/rules compila con
# BUILD_TESTING=ON y debhelper ejecuta ctest. Sin pantalla, de ahí offscreen.
ENV QT_QPA_PLATFORM=offscreen
RUN dpkg-buildpackage -us -uc -b && \
    mkdir -p /output && \
    cp ../*.deb /output/

# Etapa vacía: sólo salen los .deb, sin arrancar ningún contenedor.
FROM scratch AS export
COPY --from=builder /output/ /
