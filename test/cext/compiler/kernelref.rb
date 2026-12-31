class CextTop
end
CextLocal = 99
require_relative "kernelref"

p CextTop.answer
p CextTop::LOCAL
p CextTop::DIRECT
p CextLocal
p CextTop::GLOBAL
