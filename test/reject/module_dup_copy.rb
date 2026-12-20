# Class#dup is a new anonymous class with the receiver's methods, which a
# compiled program cannot make: answering the receiver itself made
# `String.dup.equal?(String)` true and its name "String". Refused
# (docs/limitations.md).
# spinel: reject-unsupported: dup or clone of a Class or Module
d = String.dup
p d.equal?(String), d.name
