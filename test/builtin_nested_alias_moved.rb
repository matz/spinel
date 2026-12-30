# File::Stat bound to another class through a constant that holds File: an
# alias of File::Stat made after it holds that class.
F = File
F = File
F::Stat = String
Sf = File::Stat
p Sf, Sf.new("x").class, Sf.new("x") + "y"
