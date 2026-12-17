class A
  undef puts
  def test(...)
    puts(...)
  rescue NoMethodError => e
    [e.name, e.args, e.receiver.equal?(self)]
  end
end
p A.new.test(1, "b")
p A.new.test
p A.new.test(42, key: :ok)
p A.new.test(9) { raise "unexpected yield" }
