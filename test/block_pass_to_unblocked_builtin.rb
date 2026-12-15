class Object
  def g_dump(&b) = dump(&b)
  def g_ord(&b) = ord(&b)
  def g_hex(&b) = hex(&b)
  def g_oct(&b) = oct(&b)
  def g_bytesize(&b) = bytesize(&b)
  def g_to_sym(&b) = to_sym(&b)
  def g_to_str(&b) = to_str(&b)
  def g_encoding(&b) = encoding(&b)
  def g_valid(&b) = valid_encoding?(&b)
  def g_ascii(&b) = ascii_only?(&b)
  def g_to_c(&b) = to_c(&b)

  def try(name, &block)
    public_send(name, &block) if respond_to?(name)
  end
end

class Pl
  def dump = "pl-dump"
  def ord = 7
  def hex = 8
  def oct = 9
  def bytesize = 10
  def to_sym = :pl
  def to_str = "pl-str"
  def encoding = "pl-enc"
  def valid_encoding? = :pl_valid
  def ascii_only? = :pl_ascii
  def to_c = "pl-c"
end

s = "a\tb"
pl = Pl.new
[:g_dump, :g_ord, :g_hex, :g_oct, :g_bytesize, :g_to_sym, :g_to_str, :g_encoding,
 :g_valid, :g_ascii, :g_to_c].each do |m|
  p [s.public_send(m), pl.public_send(m)]
end

vals = ["a\tb", :sym, 5, pl, nil]
vals.each { |v| p v.try(:dump) }
vals.each { |v| p v.try(:bytesize) }
