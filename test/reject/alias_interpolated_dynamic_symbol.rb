# spinel: reject-unsupported: `alias` with a dynamic interpolated symbol name is not supported by AOT compilation
# An alias with a non-constant interpolated symbol name is refused at compile time.
class R
  def abcd = 1
  x = ARGV[0] || "gh"
  alias :"ef#{x}" :abcd
end
p R.new.efgh
