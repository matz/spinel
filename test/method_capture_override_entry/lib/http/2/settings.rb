module HTTP2
  MAX_HEADER_TABLE_SIZE = 4096
  Settings = Struct.new(
    :settings_max_concurrent_streams,
    :settings_max_frame_size,
    :table_size,
  ) do
    def initialize(
      settings_max_concurrent_streams: 100,
      settings_max_frame_size: 16_384,
      table_size: MAX_HEADER_TABLE_SIZE
    )
      super
    end
  end
end
