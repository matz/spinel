# A method_added hook of the program's that loads the class's file runs at
# a def ahead of the module in the module's file: the class's include runs
# first, where the module is not there yet.
class Hooked
  def self.method_added(name) = require_relative("mixin_module_file_required_in_method_added/user")
end
def load_mix = require_relative("mixin_module_file_required_in_method_added/mix")
begin
  load_mix
rescue NameError => e
  puts "NameError: #{e.message}"
end
p defined?(HookUser), defined?(HookMix)
