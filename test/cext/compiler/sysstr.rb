require_relative "sysstr"
["config.yml", nil, ""].each do |message|
  begin
    SysStr.fail_str(message)
  rescue SystemCallError => e
    p [e.class, e.errno, e.message]
  end
end
