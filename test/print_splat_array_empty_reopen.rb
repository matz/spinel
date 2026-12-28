# The empty test of a print's splat (print_splat_last_line) is the builtin's:
# a program's Array#empty? does not decide whether $_ is printed.
class Array
  def empty? = true
end
$_ = "LAST\n"
print(*["x\n"])
print(*[].first(0))
