CC = clang
OBS_LIBS = /Applications/OBS.app/Contents/Frameworks
OBS_PLUGINS = $(HOME)/Library/Application Support/obs-studio/plugins
BUNDLE = build/raw-poker.plugin
RELEASE = build/release/raw-poker.plugin
VERSION = 0.2.1
OBS_VERSION = 33.0.3

# -isystem: where <obs-module.h> lives (and don't show warnings from OBS's code).
CFLAGS = -std=c17 -Wall -Wextra -g -isystem vendor/obs-studio/libobs -isystem vendor/include \
         -isystem vendor/nanopb -isystem generated -isystem vendor/cjson
# -bundle: build a plugin instead of a program. Link against the OBS you have installed.
LDFLAGS = -bundle -F$(OBS_LIBS) -framework libobs -lcurl

# Add new files here.
SOURCES = plugin.c card.c table.c pieces.c arrange.c naming.c seating.c board.c pot.c seat.c \
          counter.c text.c icon.c shapes.c chips.c action.c live.c sample.c \
          connection.c websocket.c frame.c feed.c link.c decode.c
HEADERS = card.h table.h pieces.h arrange.h naming.h seating.h board.h pot.h seat.h \
          counter.h text.h icon.h shapes.h chips.h action.h live.h sample.h \
          connection.h websocket.h feed.h link.h decode.h game.h
# Other people's code: nanopb reads protobuf and cJSON reads JSON.
# game.pb.c is generated from game.proto.
LIBRARIES = generated/game.pb.c vendor/nanopb/pb_decode.c \
            vendor/nanopb/pb_common.c vendor/cjson/cJSON.c

CONTENTS = $(SOURCES) $(HEADERS) $(LIBRARIES) $(wildcard samples/*.pb licenses/* icons/*) \
           shapes.effect Info.plist Makefile

# Puts everything except the program itself in the bundle $(1).
define fill_bundle
	rm -rf $(1)
	mkdir -p $(1)/Contents/MacOS $(1)/Contents/Resources
	sed 's/VERSION/$(VERSION)/' Info.plist > $(1)/Contents/Info.plist
	cp -R samples licenses icons shapes.effect $(1)/Contents/Resources/
endef

$(BUNDLE): $(CONTENTS)
	$(call fill_bundle,$(BUNDLE))
	$(CC) $(CFLAGS) $(SOURCES) $(LIBRARIES) -o $(BUNDLE)/Contents/MacOS/raw-poker $(LDFLAGS)
	codesign --force --sign - $(BUNDLE)

# For others: runs on both kinds of Mac, back to the oldest macOS that OBS runs on.
# Your OBS only has the half for your own Mac, so the linker can't look things up
# in it for the other half. -undefined dynamic_lookup leaves that to when OBS loads us.
$(RELEASE): $(CONTENTS)
	$(call fill_bundle,$(RELEASE))
	$(CC) $(CFLAGS) -g0 -O2 -arch arm64 -arch x86_64 -mmacosx-version-min=13.0 \
	  $(SOURCES) $(LIBRARIES) -o $(RELEASE)/Contents/MacOS/raw-poker \
	  -bundle -undefined dynamic_lookup -lcurl
	codesign --force --sign - $(RELEASE)

# The installer for others.
pkg: $(BUNDLE) $(RELEASE)
	rm -rf build/pkg && mkdir -p build/pkg
	pkgbuild --analyze --root build/release build/pkg/component.plist
	# Without this, the installer updates any copy it finds, like the one in build/.
	plutil -replace 0.BundleIsRelocatable -bool false build/pkg/component.plist
	pkgbuild --root build/release --component-plist build/pkg/component.plist \
	  --install-location "/Library/Application Support/obs-studio/plugins" \
	  --scripts installer/scripts --identifier no.maxdig.raw-poker-obs \
	  --version $(VERSION) build/pkg/plugin.pkg
	sed 's/VERSION/$(VERSION)/' installer/distribution.xml > build/pkg/distribution.xml
	productbuild --distribution build/pkg/distribution.xml --resources installer \
	  --package-path build/pkg build/raw-poker-obs-$(VERSION).pkg

# Other people's code that is too big to keep here: OBS's headers, and simde,
# which they need. The versions are pinned, so everyone builds with the same.
deps:
	rm -rf vendor/obs-studio vendor/simde-src vendor/include/simde
	git clone -q --depth 1 --branch $(OBS_VERSION) --filter=blob:none --sparse \
	  https://github.com/obsproject/obs-studio.git vendor/obs-studio
	git -C vendor/obs-studio sparse-checkout set libobs
	git clone -q --depth 1 --branch v0.8.2 \
	  https://github.com/simd-everywhere/simde-no-tests.git vendor/simde-src
	ln -s ../simde-src vendor/include/simde

# Check the parts that need no OBS or network. The sanitizers stop the test if it touches memory it shouldn't.
test:
	mkdir -p build
	$(CC) $(CFLAGS) -Wno-deprecated-declarations -fsanitize=address,undefined \
	  tests.c seating.c frame.c action.c counter.c feed.c link.c decode.c $(LIBRARIES) -o build/tests -lcurl
	./build/tests

# Run this after changing proto/game.proto or proto/game.options. Needs uv.
proto:
	uvx --from nanopb==0.4.9.3 --with protobuf --with grpcio-tools \
	  nanopb_generator -I proto -D generated game.proto

# Copy the plugin to where OBS looks for it. Restart OBS afterwards.
install: $(BUNDLE)
	mkdir -p "$(OBS_PLUGINS)"
	rm -rf "$(OBS_PLUGINS)/raw-poker.plugin"
	cp -R $(BUNDLE) "$(OBS_PLUGINS)/"

# The quick way to try a change: quit OBS, install, and open OBS again.
# OBS asks first if you're streaming. If it's still open after 20 seconds, we stop.
dev: $(BUNDLE)
	@osascript -e 'if application "OBS" is running then quit app "OBS"'
	@for i in $$(seq 40); do pgrep -xq OBS || break; sleep 0.5; done; \
	  ! pgrep -xq OBS || { echo "OBS is still open, so nothing was installed."; exit 1; }
	@$(MAKE) install
	open -a OBS

uninstall:
	rm -rf "$(OBS_PLUGINS)/raw-poker.plugin"

# Show our lines from the newest OBS log.
log:
	@cd "$(OBS_PLUGINS)/../logs" && grep raw-poker "$$(ls -t | head -1)"

clean:
	rm -rf build

.PHONY: pkg deps test proto install dev uninstall log clean
