# `new` on a class value the analysis cannot name binds its arguments to
# every initialize it may reach. One such initialize, defined again after
# a construction (so the construction runs an entry over its versions),
# has a parameter its signature types String, and no call with this count
# of arguments reaches it but the class value's: its entry took that
# call's object as the parameter, a conversion it cannot make. The value
# is never that class, and CRuby raises only if it ever is, so the program
# compiles and the conversion is left to run time.
class AppError < StandardError
  def initialize(message = "AppError")
    super(message)
  end
end
class NotFound < AppError; end
class HttpError < StandardError
  attr_reader :response
  def initialize(msg, res = nil)
    super(msg)
    @response = res
  end
end
class Resp
  def initialize(k) = @k = k
  def error!
    raise Object.const_get(@k).new("bad", self)
  end
end
def try(r)
  r.error!
rescue StandardError => e
  p e.class, e.message, e.respond_to?(:response) && e.response.class
end
try(Resp.new(:HttpError))
p NotFound.new.message
class NotFound
  attr_reader :model, :key
  #: (?String, ?String?, ?String?) -> void
  def initialize(message = "NotFound", model = nil, key = nil)
    @model = model
    @key = key
    super(message)
  end
end
e = NotFound.new("x", "M", "id")
p [e.message, e.model, e.key]
try(Resp.new(:HttpError))
