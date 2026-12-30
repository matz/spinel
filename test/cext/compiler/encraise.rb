require_relative "encraise"

[false, true].each do |binary|
  text = EncodedText.text(binary)
  p [text.bytes, text.encoding.name]
  begin
    EncodedText.fail(binary)
  rescue ArgumentError => e
    p [e.class, e.message.bytes, e.message.encoding.name]
  end
end
