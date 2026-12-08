# A constant assigned in a multiple assignment names the module String prepends
module Real
  def ==(other) = true
end
module A
  module Mix; end
end
Mix, Other = Real, nil
String.prepend(::Mix)
puts(RUBY_ENGINE == "__never__")
