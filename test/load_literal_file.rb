# A load that runs once, of a file nothing else loads, runs where it stands.
$LOAD_PATH.unshift File.join(__dir__, "load_literal_file", "lib")

here = "main"
p load("zz_load_a.rb")
p ZZ_LOAD_A, zz_load_a, ZzLoadA.new.name, here

# by __dir__, a file that only defines
x = load("#{__dir__}/load_literal_file/lib/zz_load_b.rb")
p x, zz_load_b

# under a condition
if x
  load File.expand_path("load_literal_file/lib/zz_load_c.rb", __dir__)
end

# a file that raises
begin
  load "zz_load_e.rb"
rescue ArgumentError => e
  p e.message
end

# no file of that name: CRuby adds no ".rb"
begin
  load "zz_load_nope.rb"
rescue LoadError => e
  puts e.message
end
begin
  load "#{__dir__}/load_literal_file/lib/zz_load_absent.rb"
rescue LoadError => e
  puts e.message.end_with?("zz_load_absent.rb")
end

# File.expand_path takes `..` off the path, and a path as it stands keeps it
p load(File.expand_path("nodir/../load_literal_file/lib/zz_load_h.rb", __dir__))
begin
  load "#{__dir__}/nodir/../load_literal_file/lib/zz_load_h2.rb"
rescue LoadError => e
  puts e.message.end_with?("zz_load_h2.rb")
end

# the file requires a helper ahead of the require below, which finds it loaded
load "zz_load_f.rb"
def zz_load_m = 3
class ZzLoadF; def q = 3; end
p zz_load_m, ZzLoadF.new.q
require_relative "load_literal_file/lib/zz_load_g"
p zz_load_m, ZzLoadF.new.q
p here
