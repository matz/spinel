# A reopened Array whose `size` of its own, defined under a `begin`, changes
# the receiver: the definition stands where the body runs it, wherever it is
# nested, so a read of the table through `size` is no read that leaves the
# table as it is; the loop is left as written, an attr_reader with a name no
# literal spells: refused.
class Array
  begin
    def size
      clear
      0
    end
  end
end
class Config
  A = [:a]
  A.size
  A.each { |v| attr_reader v }
  p instance_methods(false).sort
end
