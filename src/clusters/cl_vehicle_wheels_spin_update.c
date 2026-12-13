// cluster-entries: vehicle_wheels_spin_update
/* Installed cluster vehicle_wheels_spin_update (tools/cluster_install.py from output/cluster_pilot8/vehicle_wheels_spin_update.c); entries are patched at their original addresses by build_overlay.py --clusters. */
#include "mfl_tier2.h"
#include "mfl_fix.h"
/* DECLS-BEGIN */
/* DECLS-END */
/* Cluster vehicle_wheels_spin_update: rotates the wheel frames of a vehicle (three or four wheels, depending on the vehicle type): the
   spin angle (kept in degrees, -360..360, in the vehicle record) advances by ticks / 3000 times the wheel rotation speed, the wheel
   frame's parent is turned by the steering angle about the up axis and moved back to its place. */
extern float k_f_360;
extern float k_f_n360;
extern float k_f_3_3333333en4;
extern float g_car_62ac68;       /* wheel axis */
extern float g_car_62ac74;       /* up axis */
extern void __cdecl car_wheel_get_field_3c(int *out, int car, int wheel);
extern void __cdecl car_get_wheel_average(float *out, int car, int wheel);
extern RwFrame *RwFrameRotate(RwFrame *frame, RwV3d *axis, float angle, int combine);
extern RwFrame *RwFrameTranslate(RwFrame *frame, RwV3d *position, RwOpCombineType combine);

static RwFrame *wheel_frame_at(const VehicleRecord *vehicle, int wheel)
{
    int part = vehicle->part_frames[wheel];
    if (vehicle->field_298 == 1)
        part = vehicle->part_frames[wheel == 2 ? 0x4b : wheel + 0x21];
    return part ? *(RwFrame **)(part + 4) : NULL;
}

static void steer_wheel_frame(RwFrame *wheel, float steering)
{
    RwFrame *parent = RwFrame_object_parent(wheel);
    RwV3d position = RwFrame_modelling(parent).pos;
    RwFrameRotate(parent, (RwV3d *)&g_car_62ac74, steering, rwCOMBINEREPLACE);
    RwFrameTranslate(parent, &position, rwCOMBINEPOSTCONCAT);
}

#if MFL_FIX_DEVELOPER_NETPLAY_GROUP
void mfl_vehicle_present_wheels(const VehicleRecord *vehicle, const float spin[4], const float steering[4])
{
    int wheel, count = vehicle->field_298 == 0 ? 4 : vehicle->field_298 == 1 ? 3 : 0;
    for (wheel = 0; wheel < count; ++wheel) {
        RwFrame *frame = wheel_frame_at(vehicle, wheel);
        if (!frame)
            continue;
        RwFrameRotate(frame, (RwV3d *)&g_car_62ac68, spin[wheel], rwCOMBINEREPLACE);
        steer_wheel_frame(frame, steering[wheel]);
    }
}
#endif

/* was: EDI = vehicle record, stack = ticks */
void vehicle_wheels_spin_update_n(VehicleRecord *vehicle, unsigned int ticks)
{
    float *spin = (float *)&vehicle->part_frames[0x88];      /* spin angle of the four wheels */
    struct {
        int wheel_rotation;
        float steering;
        unsigned int ticks_copy;
    } frame;
    int wheel;

    for (wheel = 0; wheel < 4; wheel++) {
        RwFrame *wheel_frame;
        float angle;

        if (vehicle->field_298 != 0 && (vehicle->field_298 != 1 || wheel == 3))
            return;
        wheel_frame = wheel_frame_at(vehicle, wheel);
        car_wheel_get_field_3c(&frame.wheel_rotation, vehicle->index, wheel);
        frame.ticks_copy = ticks;
        angle = (float)ticks * k_f_3_3333333en4;      /* one product per statement, source order */
        angle = angle * (float)frame.wheel_rotation;
        angle = angle + spin[wheel];
        spin[wheel] = angle;
        if (k_f_360 < angle)
            spin[wheel] = angle - k_f_360;
        if (spin[wheel] < k_f_n360)
            spin[wheel] = spin[wheel] + k_f_360;
        RwFrameRotate(wheel_frame, (RwV3d *)&g_car_62ac68, spin[wheel], rwCOMBINEREPLACE);
        car_get_wheel_average(&frame.steering, vehicle->index, wheel);
        steer_wheel_frame(wheel_frame, frame.steering);
    }
}

/* entry thunk at the original address of vehicle_wheels_spin_update: register inputs (edi,s0) -> natural C vehicle_wheels_spin_update_n; ret 0 */
__declspec(naked) void vehicle_wheels_spin_update(void)
{
    __asm {
        push dword ptr [esp + 4]
        push edi
        call vehicle_wheels_spin_update_n
        add esp, 8
        ret
    }
}
