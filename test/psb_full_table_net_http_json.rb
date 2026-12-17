require "net/http"
require "json"

# net/http beside json fills the table of containers the Symbol query follows
# (PSB_PARAMS); a query that stopped there was refused at
# Net::Protocol.protocol_param's module_eval.
puts JSON.generate({ "a" => [1, 2] })
puts Net::HTTP::Get.new("/x").path
