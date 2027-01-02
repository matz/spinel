# The program's downcase answers nil, and its method_missing the call on that nil: the load finds its file.
def method_missing(name, *) = name == :delete ? "lib" : nil
class String
  def downcase = nil
end
load File.join(__dir__, "load_beside_core_reopened", "libx".downcase.delete("x"), "zz_leaf.rb")
