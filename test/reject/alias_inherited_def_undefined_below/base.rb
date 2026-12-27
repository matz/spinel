class Root
  def deny = "root"
end
class Base < Root
  undef deny
end
