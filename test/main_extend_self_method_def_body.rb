module M
  def self.x = :mx
end
extend M
begin
  p x
rescue NameError => e
  p e.class
end
def run
  x
rescue NameError => e
  e.class
end
p run
