# A later Object method must not make every class answer at an earlier
# capture. A singleton method already present on one class still wins.
class Early
  def self.capture_probe = :own
end
class Late; end

[Early, Late, String].each do |k|
  begin
    p k.method(:capture_probe).name
  rescue NameError
    p :missing
  end
  begin
    p k.public_method(:capture_probe).name
  rescue NameError
    p :missing
  end
end

class Object
  def capture_probe = :shared
end

[Early, Late, String].each do |k|
  p k.method(:capture_probe).call
  p k.public_method(:capture_probe).call
end

# A top-level def also becomes available only when it runs.
k = [Early, Late, String][ARGV.size]
begin
  p k.method(:later_top).name
rescue NameError
  p :missing_top
end
def later_top = :top
