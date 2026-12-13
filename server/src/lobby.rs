//! Room settings are shared by the console and the native lobby. The authoritative game resolves the
//! selected setup index against its own tables and publishes the native setup.
use crate::wire::Layout;
use serde::Serialize;

#[derive(Clone, Copy, Debug, PartialEq, Eq, Serialize)]
pub struct RaceOptions {
    pub index: u8,
    pub powerups: u8,
    pub length: u8,
    pub markers: u8,
    pub vehicle: u8,
    pub model_group: u8,
}

impl RaceOptions {
    pub fn parse(command: &str) -> Option<Self> {
        let mut words = command.strip_prefix("configure ")?.split_ascii_whitespace();
        let [index, powerups, length, markers, vehicle] =
            std::array::from_fn(|_| words.next().and_then(|word| word.parse::<u8>().ok()));
        let (index, powerups, length, markers, vehicle) =
            (index?, powerups?, length?, markers?, vehicle?);
        let model_group = match words.next() {
            Some(value) => value.parse::<u8>().ok()?,
            None => index % 15,
        };
        // The last four entries of the stock Standard Play table are empty.
        if words.next().is_some()
            || model_group >= 15
            || index >= 41
            || powerups >= 3
            || length >= 3
            || markers > 1
            || vehicle >= 4
        {
            return None;
        }
        Some(Self {
            index,
            powerups,
            length,
            markers,
            vehicle,
            model_group,
        })
    }
}

#[derive(Clone, Copy, Debug, Serialize)]
pub struct Match {
    pub id: u32,
    pub options: RaceOptions,
    pub guest_vehicles: [u8; 3],
    pub colours: [u8; 4],
    pub roster: [u8; 4],
}

impl Match {
    pub fn drivers(&self) -> u8 {
        self.roster.iter().take_while(|&&slot| slot != 0).count() as u8
    }

    pub fn race_slot(&self, room_slot: u8) -> Option<u8> {
        self.roster.iter().position(|&slot| slot == room_slot).map(|index| index as u8 + 1)
    }

    pub fn environment(&self, layout: Layout) -> String {
        let o = self.options;
        let guests = layout.slots() - 1;
        let mut settings = format!(
            "{},{},{},{},{}",
            o.index, o.powerups, o.length, o.markers, o.vehicle
        );
        for vehicle in &self.guest_vehicles[..guests] {
            settings.push_str(&format!(",{vehicle}"));
        }
        settings
    }

    pub fn colour_environment(&self, drivers: u8) -> String {
        self.colours[..drivers as usize]
            .iter()
            .map(|&colour| char::from(b'0' + colour))
            .collect()
    }

    pub fn matches_setup(&self, packet: &[u8], layout: Layout) -> bool {
        let o = self.options;
        let slots = layout.slots();
        let guests = slots - 1;
        let colour_start = 24 + slots;
        packet[18] == o.index
            && packet[20..25] == [o.model_group, o.powerups, o.length, o.markers, o.vehicle]
            && packet[25..25 + guests] == self.guest_vehicles[..guests]
            && packet[colour_start..colour_start + layout.drivers as usize]
                == self.colours[..layout.drivers as usize]
    }
}

#[derive(Debug, Default, Serialize)]
pub struct Lobby {
    pub options: Option<RaceOptions>,
    pub host_colour: u8,
    pub revision: u32,
    pub current_match: Option<Match>,
    completed: u32,
}

impl Lobby {
    pub fn configure(&mut self, options: RaceOptions) {
        self.options = Some(options);
        self.revision = self.revision.wrapping_add(1);
    }

    pub fn begin(&mut self, guest_vehicles: [u8; 3], colours: [u8; 4], roster: [u8; 4]) -> Option<Match> {
        if self.current_match.is_some() {
            return None;
        }
        let race = Match {
            id: self.completed.checked_add(1)?,
            options: self.options?,
            guest_vehicles,
            colours,
            roster,
        };
        self.current_match = Some(race);
        Some(race)
    }

    pub fn finish(&mut self) -> bool {
        if let Some(race) = self.current_match.take() {
            self.completed = race.id;
            self.revision = self.revision.wrapping_add(1);
            true
        } else {
            false
        }
    }
}
