
cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(mein_projekt)

target_sources(app PRIVATE src/main.c src/web.c)

# Speicherbereich fuer die Webseiten-Adressen (HTTP_RESOURCE_DEFINE)
zephyr_linker_sources(SECTIONS sections-rom.ld)

# index.html wird beim Bauen gepackt (gzip) und als Byte-Array in web.c eingebunden
generate_inc_file_for_target(app src/index.html
  ${ZEPHYR_BINARY_DIR}/include/generated/index.html.gz.inc --gzip)
