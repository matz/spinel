# A method the program defines under an ffi_ / native_ name is an ordinary
# call: its arguments are evaluated, and a Symbol among them keeps the
# symbol runtime (not a directive argument the analysis only reads).
def ffi_sink(x) = 0
def native_echo(v) = v
ffi_sink(puts(:token))
p native_echo(:sym)
p native_echo([1, :two])
