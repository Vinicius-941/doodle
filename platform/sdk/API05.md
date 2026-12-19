# Doo 0.5 · Índice de funções

Nomes literais coletados do registro de funções. Famílias geradas por laços podem ser consultadas pelo comando doc. Algumas funções dependem do console.

## vm-runtime/data.inc

`array_sort`, `buffer_new`, `mat4_mul`, `noise2`, `quat_axis`, `quat_rotate`, `queue_take`, `set_new`

## vm-runtime/stdlib.cpp

`angle_difference`, `approach`, `arctan2`, `array_contains`, `array_create`, `array_delete`, `array_insert`, `array_length`, `array_pop`, `array_push`, `array_reverse`, `array_sum`, `assert`, `bytes_length`, `choose`, `clamp`, `irandom`, `irandom_range`, `lengthdir_x`, `lengthdir_y`, `lerp`, `max`, `mean`, `min`, `point_direction`, `point_distance`, `point_distance_3d`, `power`, `random`, `random_range`, `random_set_seed`, `range`, `real`, `smoothstep`, `string`, `string_char_at`, `string_copy`, `string_delete`, `string_insert`, `string_length`, `string_lower`, `string_pos`, `string_repeat`, `string_replace_all`, `string_upper`, `struct_exists`, `struct_get`, `struct_get_names`, `struct_remove`, `struct_set`, `wrap`

## vm-runtime/sweep.inc

`sweep_convex2`, `sweep_sphere`

## vm-runtime/tasks.inc

`attempt`, `gc_collect`, `invoke`, `raise`, `signal`, `task_cancel`, `task_start`

## vm-runtime/vm.cpp

`instance_destroy`, `instance_exists`, `instance_find`, `instance_nearest`, `instance_number`, `object_is`, `object_name`, `show_debug_message`, `vec3`

## sdk/physics.cpp

`apply_impulse`, `circle_hits`, `ground_below`, `raycast`, `rect_hits`, `terrain_height`

## sdk/text_api.h

`draw_text`, `string_shorten`, `string_width`, `string_wrap`

## platform/guest/game.cpp

`asset_read`, `audio_listener`, `audio_play_at`, `button_check_released`, `draw_voxels`, `frame_rate`, `heightmap_read`, `input_unit`, `instance_create`, `language`, `pad_connected`, `physics_alpha`, `physics_rate`, `ram_largest_free`, `ram_limit`, `ram_peak`, `ram_used`, `region`, `voxel_column`