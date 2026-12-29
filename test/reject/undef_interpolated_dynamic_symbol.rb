# spinel: reject-unsupported: `undef` with a dynamic interpolated symbol name is not supported by AOT compilation
# An undef with a non-constant interpolated symbol name is refused at compile time.
class R
  def abcd = 1
  x = ARGV[0] || "cd"
  undef :"ab#{x}"
end
p R.new.abcd
