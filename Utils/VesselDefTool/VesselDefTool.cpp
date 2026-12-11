// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// VesselDefTool: check and format vessel definitions (Doc/VesselDef.md)
// without Orbiter.
//   VesselDefTool check <vessel.def>...   findings; exit 1 on errors
//   VesselDefTool fmt <in> [<out>]         canonical form (to stdout, or out)
//   VesselDefTool mass <vessel.def>        empty mass, CG, inertia from the parts
//   VesselDefTool hash <vessel.def>        the DEFHASH of the definition

#include "VesselDef.h"
#include <cstdio>
#include <cstring>
#include <iostream>

using namespace vdef;

static int Usage ()
{
	fprintf(stderr, "usage: VesselDefTool check <file>... | fmt <in> [<out>] | mass <file> | hash <file>\n");
	return 2;
}

int main (int argc, char **argv)
{
	if (argc < 3) return Usage();
	std::string cmd = argv[1];
	if (cmd == "check") {
		int rc = 0;
		for (int i = 2; i < argc; i++) {
			VesselDef d;
			std::vector<Finding> f;
			if (ParseFile(argv[i], d, f)) Validate(d, f);
			for (const auto &x : f) printf("%s: %s\n", argv[i], ToString(x).c_str());
			if (HasErrors(f)) rc = 1;
			else printf("%s: ok\n", argv[i]);
		}
		return rc;
	}
	VesselDef d;
	std::vector<Finding> f;
	if (!ParseFile(argv[2], d, f)) {
		for (const auto &x : f) fprintf(stderr, "%s: %s\n", argv[2], ToString(x).c_str());
		return 1;
	}
	if (cmd == "fmt") {
		if (argc > 3) return WriteFile(argv[3], d) ? 0 : 1;
		std::cout << Write(d);
		return 0;
	}
	if (cmd == "mass") {
		MassProps m = ComputeMassProps(d);
		printf("mass %.10g kg\ncg %.10g %.10g %.10g m\npmi %.10g %.10g %.10g m^2\n", m.mass, m.cg[0], m.cg[1], m.cg[2], m.pmi[0], m.pmi[1], m.pmi[2]);
		return 0;
	}
	if (cmd == "hash") {
		printf("%s\n", Hash(d).c_str());
		return 0;
	}
	return Usage();
}
