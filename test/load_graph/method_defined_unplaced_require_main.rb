# A file required from inside a method body is unplaced and walked after main.rb;
# a top-level method_defined? guard in main.rb must not fold to false ahead of it.
def load_patch
  require_relative "method_defined_unplaced_require_lib"
end
load_patch
if String.method_defined?(:lg_unplaced_marker, false)
  puts :yes
else
  puts :no
end
