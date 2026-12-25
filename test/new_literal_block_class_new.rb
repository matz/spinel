# A new the program defines on Class is every class's: the block it uses stays.
class Plain; end
class Class
  def new = yield
end
p Plain.new { 7 }
class Later < Plain; end
p Later.new { |*| :later }
