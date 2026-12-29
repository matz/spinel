dir = File.expand_path("../autoload_shared_directory", __FILE__)
autoload :One, File.join(dir, "one")
autoload :Two, dir + "/two"
here = File.expand_path("..", __FILE__)
autoload :Three, here + "/autoload_shared_directory/three"
p Two.new.go, One.new.go
p Three.new.go
