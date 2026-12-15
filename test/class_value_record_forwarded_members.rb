P = Struct.new(:app, :opt)
D = Data.define(:app)

class Builder
  def initialize = @constructors = []
  def use(record, *args, **kw)
    @constructors << proc { |app| record.new(app, *args, **kw) }
  end

  def build(app) = @constructors.map { |ctor| ctor.call(app) }
end

builder = Builder.new
builder.use(P.itself, 6)
builder.use(P.tap { }, 7)
builder.use(D.itself)
p builder.build(5)
