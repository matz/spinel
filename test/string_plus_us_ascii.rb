# `a + b` of Strings takes the encoding the two share, or the one an
# ASCII-only operand gives way to: US-ASCII is kept as BINARY is.
def e(s) = [s, s.encoding.to_s, s.valid_encoding?]
def t = (yield rescue [$!.class, $!.message])
def box(v) = [v, 1, nil][0]
A = "plain".encode("US-ASCII")
E = "".encode("US-ASCII")
BAD = "\xfe".dup.force_encoding("US-ASCII")
UTF = "utf"
HIGH = "\u00e9"
BIN = "bin".b

p e(A + A), e(A + UTF), e(UTF + A), e(A + HIGH), e(HIGH + A)
p e(A + BIN), e(BIN + A), e(A + "\xff".b), e("\xff".b + A)
p e(A + "lit"), e("lit" + A), e(A + "\u00e9"), e(A + ""), e("" + A)
p e(E + E), e(E + UTF), e(UTF + E), e(E + HIGH), e(E + BIN), e(E + "")
p e(BAD + BAD), e(BAD + UTF), e(BAD + "x"), e("x" + BAD), e(E + BAD), e(A + BAD)
p t { BAD + "\xff".b }, t { "\xff".b + BAD }

p e(A + A + A), e(A + UTF + A), e(UTF + A + A), e(A + "-" + A + "."), e("-" + A + "-")
p e(box(A) + A), e(A + box(A)), e(box(A) + box(UTF)), e(box(UTF) + A), e(box(A) + "x")

m = +"a"
m.force_encoding("US-ASCII")
p e(m + A), e(m + "x"), e(UTF + m)
s = A
s += A
p e(s)
s += "x"
p e(s)
s = "x"
s += A
p e(s)

p e(A.sub("p", "q") + A.upcase), e(A.byteslice(1, 2) + A.reverse), e(A.dup.concat(A))
p e([A, A].inject(:+)), e([A, UTF].reduce { |x, y| x + y }), e(A.send(:+, A))
p e([A, A].sum(E)), e([A, A].sum("")), e([A, UTF].sum(E)), e([A, HIGH].sum(E)), e([BIN, BIN].sum("".b))
p e(box([A, A]).sum(E)), e([A, 1][0, 1].sum(E)), e(box([BIN]).sum("".b))

sum = A + A
p sum == "plainplain", sum.hash == "plainplain".hash, { "plainplain" => 1 }[sum], sum.to_sym
