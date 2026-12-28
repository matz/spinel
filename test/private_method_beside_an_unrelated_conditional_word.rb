# A `private` under a condition in one class says nothing about another: a rescued exception's private methods stay private.
class Unrelated
  if ARGV.empty?
    private def whatever = 1
  end
end
class Guarded < StandardError
  private def sec = 1
  protected def pro = 2
  def open = 3
end
class Sub < Guarded; end
def t(label)
  r = yield
  puts "#{label}: #{r.class}"
rescue NameError => e
  puts "#{label}: #{e.class} #{e.name.inspect}"
end
Unrelated.new
[Guarded, Sub].each do |k|
  begin
    raise k
  rescue => e
    t("call") { e.sec }
    t("protected call") { e.pro }
    t("public_send") { e.public_send(:sec) }
    t("send") { e.send(:sec) }
    t("public_method") { e.public_method(:sec) }
    t("method") { e.method(:sec).call }
    t("public_method of a protected") { e.public_method(:pro) }
    t("public_method of a public") { e.public_method(:open).call }
  end
end
