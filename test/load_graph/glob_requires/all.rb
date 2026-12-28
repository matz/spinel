ALL = [:all]
Dir[File.join(__dir__, "*.rb")].each { |f| require f }
ALL << :end
