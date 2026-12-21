def mapped = "å".upcase(:ascii)
def turkish = "i".upcase(:turkic)

p mapped, turkish
begin
  class String
    def upcase(option) = option
  end
ensure
  nil
end
p mapped, turkish
