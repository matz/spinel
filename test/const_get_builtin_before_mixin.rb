# const_get on a builtin class finds the class's own constant ahead of one
# of the same name in a module the class includes.
module Shadow
  DIG = 8
  IGNORECASE = 80
  WNOHANG = 90
  SEPARATOR = "z"
  EXTRA = 5
end
class Float
  include Shadow
end
class Regexp
  prepend Shadow
end
module Process
  include Shadow
end
class File
  include Shadow
end

p Float.const_get(:DIG) == Float::DIG, Float.const_get("DIG", false) == Float::DIG
p Regexp.const_get(:IGNORECASE), File.const_get(:SEPARATOR)
p Process.const_get(:WNOHANG) == Process::WNOHANG

# a class known when the program runs
kinds = [Float, Regexp, 1]
p kinds[0].const_get(:DIG) == 15, kinds[0].const_get(:DIG, false) == 15
p kinds[1].const_get(:IGNORECASE), kinds[1].const_get(:IGNORECASE, false)

# the module's own, and a name the builtin lacks
p Shadow.const_get(:DIG), Float.const_get(:EXTRA), kinds[1].const_get(:EXTRA)
begin
  Float.const_get(:EXTRA, false)
rescue NameError => e
  puts e.message
end

# a constant the program writes into the class
class Complex
  include Shadow
  DIG = 9
end
p Complex.const_get(:DIG), [Complex, 1][0].const_get(:DIG)

# a path through a class known when the program runs, and a value of
# another kind than the module's
module Text
  IGNORECASE = "text"
end
class Regexp
  include Text
end
held = [Float, Complex, Regexp, Shadow]
p held[0]::DIG == 15, held[1]::DIG, held[2]::IGNORECASE, held[3]::IGNORECASE
p Text::IGNORECASE

# a write through such a path reaches each class's own array
class Ints
  DIG = [1]
end
class Words
  DIG = ["a"]
end
class Table
  MAX_10_EXP = { a: 1 }
end
module Shadow
  MAX_10_EXP = 2
end
[Ints, Words].each { |k| k::DIG << "x" << 2.5 }
[Table].each { |k| k::MAX_10_EXP["s"] = nil }
p Ints::DIG, Words::DIG, Table::MAX_10_EXP
