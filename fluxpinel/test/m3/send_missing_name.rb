def check
  yield
rescue ArgumentError, NoMethodError => e
  p [e.class, e.message]
end

class Plain
  def inside
    check { send }
    check { public_send }
    check { __send__ }
  end
end
Plain.new.inside
[Plain.new, "", 1, nil, Plain].each do |x|
  check { x.send }
  check { x.__send__ { 1 } }
  check { x.public_send }
end
class Custom
  def send = :send
  def public_send = :public
end
p Custom.new.send, Custom.new.public_send
class Gone
  undef_method :send
  def method_missing(name, *) = name
end
p Gone.new.send
check { BasicObject.new.__send__ }
