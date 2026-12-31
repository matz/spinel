require_relative "objenc"

p ObjEnc.of("a").name, ObjEnc.of("a".b).name
p ObjEnc.of(:a).name, ObjEnc.of(:café).name
p ObjEnc.of(Encoding::UTF_8) == Encoding::UTF_8
p ObjEnc.of(/plain/).name, ObjEnc.of(/café/).name
begin
  ObjEnc.of(42)
rescue TypeError => e
  p e.message
end
p ObjEnc.of(:"a\0é").name
class Pretender
  def encoding = Encoding::UTF_8
end
begin
  ObjEnc.of(Pretender.new)
rescue TypeError => e
  p e.message
end
