# --emit-rbs types ARGF by the class RBS declares the constant as,
# RBS::Unnamed::ARGFClass: RBS has no type named ARGF.
def src = ARGF
def name_of(a) = a.filename
p name_of(src)
