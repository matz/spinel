# A parenthesized constant an autoload registered, as an argument after a
# read of a global its file read when it loaded: the call sees both.
$x = +"old"
autoload :LZ, File.join(__dir__, "inert_const_lazy_arg_lib")
def f(a, b); p [a, b]; end
f($x, (LZ))
p $x
