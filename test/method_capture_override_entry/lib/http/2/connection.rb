module HTTP2
  class Connection
    include Emitter
    def initialize(settings = {})
      @local_settings  = Settings.new(**settings)
      @remote_settings = Settings.new(settings_max_concurrent_streams: Framer::MAX_STREAM_ID)
      @compressor   = Header::Compressor.new(@local_settings)
      @decompressor = Header::Decompressor.new(@local_settings)
      @streams = {}
      @framer = Framer.new(@local_settings.settings_max_frame_size)
      @listeners = Hash.new { |hash, key| hash[key] = [] }
    end
    def new_stream(**args)
      stream = activate_stream(
        id: @stream_id,
      )
    end
    def window_update(increment)
      if @state == :waiting_magic
        if @recv_buffer.size < 24
          case frame_type
          when :headers
            if @streams_locally_reset.key?(stream_id)
              if frame_type == :data
              end
            end
          end
        end
      end
    end
    def send_frame(frame)
      frame_type = frame[:type] #: Symbol
      puts "Connection#send_frame #{frame_type}"
      case frame_type
      when :headers, :push_promise
        encode_headers(frame) # HEADERS and PUSH_PROMISE may create more than one frame
        if frame_type == :rst_stream && frame[:error] == :protocol_error
        end
      end
    end
    def captured_bound
      method(:send_frame)
    end
    def captured
      [method(:send_frame).unbind].first
    end
    def encode(frame)
      emit(:frame, @framer.generate(frame))
    end
    def connection_management(frame)
      case @state
      when :waiting_connection_preface
      end
      settings.each do |key, v|
        case key
        when :settings_enable_push
          case role
          when :server
          end
        end
      end
      settings.each do |key, v|
        case side
        when :local
          case side
          when :local
            @streams.each_value do |stream|
            end
          end
          case side
          when :local
          end
        end
      end
    end
    def encode_headers(headers_frame)
      headers_payload = headers_frame[:payload]
      begin
        payload = headers_payload.is_a?(String) ? headers_payload : @compressor.encode(headers_payload)
      end
      headers_frame[:payload] = payload
      max_frame_size = @remote_settings.settings_max_frame_size
      if payload.bytesize <= max_frame_size
        encode(headers_frame)
        return
      end
      while offset < total
        continuation_frame = {
        } #: continuation_frame
      end
    end
    def activate_stream(id:, max_concurrent_streams: @local_settings.settings_max_concurrent_streams, **args)
      stream = Stream.new(connection: self, id: id, **args)
      stream.once(:close) do
        if @oldest_stream_recently_closed && (now - @oldest_stream_recently_closed) > 15
          @streams_recently_closed.delete_if do |closed_id, since|
          end
        end
      end
      stream.on(:frame, &method(:send_frame))
      @streams[id] = stream
    end
  end
end
