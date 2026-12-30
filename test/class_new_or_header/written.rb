module Shelf
  class Box
    class Full < IOError; end
    class Empty < IOError
      INSIDE = name
    end
    def put = raise(Full, "written")
  end
end
