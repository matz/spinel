# The program's own methods make these paths, or a load does not run: each is
# compiled with the builtin methods.
class String
  def capitalize = "lib"
  def downcase = "zz".capitalize
  def strip = "zz"
end
load File.join(__dir__, "load_beside_core_reopened", "LIB".downcase, "zz_leaf.rb")
load File.join(__dir__, "load_beside_core_reopened", "lib ".strip, "zz_first.rb") if ARGV.any?
puts :done
exit 0 if ARGV.empty?
load File.join(__dir__, "load_beside_core_reopened", "lib ".strip, "zz_last.rb")
