# A class method that a later define_singleton_method may replace is called
# through an entry def the compiler makes, with the parameters `*__condr,
# **__condk`. --warn-widen lists the parameters of the two versions, which
# are the program's, and no parameter of the entry (the Makefile's
# infer-test compiles this with --warn-widen).
module Frame
  def self.length(buffer, position)
    (buffer.getbyte(position) << 16) | buffer.getbyte(position + 1)
  end
end
p Frame.length("abc", 0)
Frame.define_singleton_method(:length) { |b, q| 7 } if ARGV.size > 3
p Frame.length("abc", 1)
