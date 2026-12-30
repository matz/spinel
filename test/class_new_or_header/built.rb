module Shelf
  class Box
    Full = Class.new(IOError)
    Empty = Class.new(IOError)
    def put = raise(Full, "built")
  end
end
