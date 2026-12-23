def nested_match(arg)
  /(body)/ =~ "body"
  yield
  p $1
  arg
end

class OuterMatch
  def run(arg)
    /(parent)/ =~ "parent"
    yield
    p $1
    arg
  end
end

class ChildMatch < OuterMatch
  def run(arg)
    /(child)/ =~ "child"
    super(/(argument)/ =~ arg) { p $1 }
    p $1
  end
end

/(before)/ =~ "before"
nested_match(nested_match(/(leaf)/ =~ "leaf") { p $1 }) { p $1 }
p $1
ChildMatch.new.run("argument") { p $1 }
p $1
