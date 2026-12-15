# A class only a file a computed require would load defines, a file the
# program was not compiled with (here one that does not exist): the
# require raises LoadError where it runs, and a use of the class raises
# NameError there, as an argument of puts or print, in a call chain, or
# as a receiver. It was refused at compile time as a puts argument. A
# file the program was compiled with is loaded already.
require_relative "computed_require_uncompiled_class/loader"
require_relative "computed_require_uncompiled_class/known"
p PluginSet.new(%w[known]).load_all
puts KnownPlugin.name_of
begin
  PluginSet.new(%w[missing_plugin]).load_all
rescue LoadError => e
  puts "LoadError #{File.basename(e.path)}"
end
begin
  puts MissingPlugin.name_of
rescue NameError => e
  puts e.message
end
begin
  puts MissingPlugin.name_of.upcase
rescue NameError => e
  puts e.message
end
begin
  print "never ", MissingPlugin.name_of, "\n"
rescue NameError => e
  puts e.message
end
begin
  p MissingPlugin.new
rescue NameError => e
  puts e.message
end
