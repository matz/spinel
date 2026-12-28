# A BEGIN block runs before a reopened Integer#to_s is made, wherever it
# stands, so its Range text keeps the digits.
class Integer; def to_s(*) = "I"; end
BEGIN { p (1..2).to_s }
