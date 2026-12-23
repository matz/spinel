# Its top level raises LoadError the first time it loads.
raise LoadError, "raiser: a library it needs is missing"
