# Plain make is static only. Packaging requires a manual Actions dispatch.
.PHONY: check package
check:
	python3 -B tools/check_source.py

TARGETS ?= both
export TARGETS
package: check
	python3 -B tools/build-manual.py --scheme "$$TARGETS"
