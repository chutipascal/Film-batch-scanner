#############################################################################
# Makefile MULTI-ARCHIVO para Epson V600 Viewer
#############################################################################

# Ejecutable Final
TARGET = visor_v600

# Compilador y Flags
CXX = g++
PKGS = Qt5Widgets Qt5Gui Qt5Concurrent Qt5Network Qt5Core opencv4
CXXFLAGS = -fPIC -std=c++11 -Wall `pkg-config --cflags $(PKGS)`
LDFLAGS = `pkg-config --libs $(PKGS)` -lsane

# Archivos Fuente
SOURCES = main.cpp scanner_app.cpp photo_editor.cpp sane_scanner.cpp dust_removal.cpp film_frames.cpp remote_control.cpp remote_commands.cpp photo_strip.cpp

# Headers que tienen Q_OBJECT (Necesitan MOC)
HEADERS_MOC = scanner_app.h photo_editor.h remote_control.h photo_strip.h

# Objetos normales
OBJECTS = $(SOURCES:.cpp=.o)

# Archivos generados por MOC (moc_*.cpp)
MOC_SOURCES = $(HEADERS_MOC:%.h=moc_%.cpp)
MOC_OBJECTS = $(MOC_SOURCES:.cpp=.o)

# Dependencias de cabeceras: al compilar, -MMD escribe en cada .d las
# cabeceras que usa ese .o (y -MP evita errores si se borra una), así que
# tocar un .h recompila todo lo que lo incluye.
DEPS = $(OBJECTS:.o=.d) $(MOC_OBJECTS:.o=.d)

# --- REGLAS ---

all: $(TARGET)

# 1. Enlazar todo (Objetos normales + Objetos MOC)
$(TARGET): $(OBJECTS) $(MOC_OBJECTS)
	@echo "Enlazando $(TARGET)..."
	$(CXX) -o $(TARGET) $(OBJECTS) $(MOC_OBJECTS) $(LDFLAGS)

# 2. Compilar .cpp normales a .o
%.o: %.cpp
	@echo "Compilando $<..."
	$(CXX) -c $(CXXFLAGS) -MMD -MP $< -o $@

# 3. Generar archivos moc_*.cpp a partir de headers .h
moc_%.cpp: %.h
	@echo "Generando MOC para $<..."
	moc $< -o $@

# Limpieza
clean:
	rm -f $(TARGET) $(OBJECTS) $(MOC_SOURCES) $(MOC_OBJECTS) $(DEPS)

.PHONY: all clean

# Conservar los moc_*.cpp (si make los borra como intermedios, las
# dependencias los vuelven a pedir y se reenlaza siempre)
.SECONDARY: $(MOC_SOURCES)

# Cargar las dependencias generadas (no existen hasta la primera compilación)
-include $(DEPS)
