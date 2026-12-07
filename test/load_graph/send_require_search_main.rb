# send(:require, ...) and send(:require_relative, ...) with literal or dynamic
# paths must search loaded candidates and raise LoadError when absent, without
# interfering with user-defined #require methods.
require_relative "send_require_search_lib"
require "socket"

p send(:require_relative, "send_require_search_lib")
p send(:require, "socket")
p Kernel.send(:require, "socket")
dyn = "socket"
p send(:require, dyn)

begin
  p send(:require, "no_such_spinel_send_require_lib")
rescue LoadError
  puts "missing_require_load_error"
end

begin
  p Kernel.send(:require, "no_such_spinel_send_kernel_req")
rescue LoadError
  puts "missing_kernel_require_load_error"
end

begin
  p send(:require_relative, "no_such_spinel_send_require_rel")
rescue LoadError
  puts "missing_require_relative_load_error"
end

class CustomReq
  def require(tok)
    "custom:#{tok}"
  end
end

puts CustomReq.new.require("ok")

class PathLike
  def to_path
    "send_require_search_lib"
  end
  def to_s
    "no_such_to_s_path"
  end
end

p send(:require_relative, PathLike.new)

class EvalReqHost
  class_eval <<~'RUBY', '/no_such_eval_dir/virtual.rb', 1
    begin
      send(:require_relative, "send_require_search_lib")
    rescue LoadError
      puts "eval_explicit_file_dir"
    end
  RUBY

  class_eval <<~'RUBY'
    begin
      send(:require_relative, "send_require_search_lib")
    rescue LoadError
      puts "eval_unnamed_load_error"
    end
  RUBY

  old_home = ENV["HOME"]
  ENV["HOME"] = File.dirname(__FILE__)
  class_eval <<~'RUBY', '~/virtual.rb', 1
    begin
      send(:require_relative, "send_require_search_lib")
    rescue LoadError
      puts "eval_literal_tilde_dir"
    end
  RUBY
  ENV["HOME"] = old_home
end
