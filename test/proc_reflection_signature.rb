def signature(x, a: 1, b:, c: 2, d:, **rest, &blk)
end

strict = ->(x, a: 1, b:, c: 2, d:, **rest, &blk) {}
loose = proc { |x, a: 1, b:, c: 2, d:, **rest, &blk| }
p method(:signature).parameters
p strict.parameters, strict.arity
p loose.parameters, loose.arity
p loose.parameters(lambda: true)
p ->(a, **nil) {}.parameters
p proc { |a, **nil, &b| }.parameters

wide = proc do |a01, a02, a03, a04, a05, a06, a07, a08, a09, a10,
                a11, a12, a13, a14, a15, a16, a17, a18, a19, a20,
                a21, a22, a23, a24, a25, a26, a27, a28, a29, a30,
                a31, a32, a33, a34, a35, a36, a37, a38, a39, a40,
                a41, a42, a43, a44, a45, a46, a47, a48, a49, a50,
                a51, a52, a53, a54, a55, a56, a57, a58, a59, a60,
                a61, a62, a63, a64, a65|
end
p wide.parameters.size, wide.parameters.last, wide.arity
