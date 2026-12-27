# Copyright (c) Martin Schweiger
# Licensed under the MIT License

# CELBODY selects the output folder Modules/Celbody/<CELBODY>/Atmosphere,
# where Orbiter looks for the atmosphere modules of a planet.
set(CELBODY Earth)
add_subdirectory(
	EarthAtm2006
)
add_subdirectory(
	EarthAtmJ71G
)
add_subdirectory(
	EarthAtmNRLMSISE00
)

set(CELBODY Mars)
add_subdirectory(
	MarsAtm2006
)

set(CELBODY Venus)
add_subdirectory(
	VenusAtm2006
)
