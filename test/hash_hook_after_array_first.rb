# Array#first becomes [] after the hook plan is made. With a Struct
# present the later load analysis can count [] as a constructor.
Record = Struct.new(:value)
p [1].first

class Key
  p :start
  private
  def hash
    p :hash
    7
  end
  public :hash

  # A potential writer creates a version cell. No reader keeps it.
  def self.remove_hash
    remove_method :hash
  end
end

key = Key.new
p({key => 1}[key])
