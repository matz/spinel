class ReqP
  def m = :required
end
module RM
  class Deep
    def d = :deep
  end
end

# (classes main defines nearer, and one it reopens)
class Near; end
module Own
  class Array; end
end
