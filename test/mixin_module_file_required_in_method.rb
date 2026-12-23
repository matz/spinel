# A mixin whose module is in a file the class's file requires ahead of it,
# where a method requires the class's file too: no one require places either
# file, and the module is there all the same.
require_relative "mixin_module_file_required_in_method/shop"
require_relative "mixin_module_file_required_in_method/all"
p Shop.item.label
p Shop::Item.kind
p Shop::Item.new.price

# required through another file, and by a path
require_relative "mixin_module_file_required_in_method/last"
require_relative "mixin_module_file_required_in_method/both"
p Last.made.word

# the module's file loads the class's file itself, before it makes the module
def load_loop = require_relative("mixin_module_file_required_in_method/loop_user")
begin
  require_relative "mixin_module_file_required_in_method/loop"
rescue NameError => e
  puts "NameError: #{e.message}"
end
p LoopUser.new.respond_to?(:looped)

# the module of that name it requires is another one
def load_other = require_relative("mixin_module_file_required_in_method/other_user")
begin
  load_other
rescue NameError => e
  puts "NameError: #{e.message}"
end

# the class's file does not require the module's, which loads after it
def load_early = require_relative("mixin_module_file_required_in_method/early")
def load_tardy = require_relative("mixin_module_file_required_in_method/tardy")
begin
  load_early
rescue NameError => e
  puts "NameError: #{e.message}"
end
load_tardy
def load_mix = require_relative("mixin_module_file_required_in_method/mix")
load_mix
p Tardy.name, Early.new.respond_to?(:late), Early.include?(Tardy)
p Other::Mix.name, Mix.name

# a constant of the name another namespace assigns
def load_path_user = require_relative("mixin_module_file_required_in_method/path_user")
def load_path_mix = require_relative("mixin_module_file_required_in_method/path_mix")
begin
  load_path_user
rescue NameError => e
  puts "NameError: #{e.message}"
end
load_path_mix
p PathMix.name
