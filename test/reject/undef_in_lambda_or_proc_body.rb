# spinel: reject-unsupported: `undef` in a lambda is not supported here
# An undef in a lambda's or a Proc's body is refused for where it runs: the
# load record does not order it against the calls, which kept calling the
# method after the body ran.
def yo = :one
-> { undef yo }.call
proc { undef yo }.call
p yo
